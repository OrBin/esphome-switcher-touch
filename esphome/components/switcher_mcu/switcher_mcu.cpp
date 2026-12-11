#include "switcher_mcu.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#ifdef USE_CAPTIVE_PORTAL
#include "esphome/components/captive_portal/captive_portal.h"
#endif
#ifdef USE_ESP8266
extern "C" {
#include <user_interface.h>
}
#endif

namespace esphome::switcher_mcu {

static const char *const TAG = "switcher_mcu";

static uint32_t auto_off_minutes(number::Number *n) {
  if (n == nullptr || !n->has_state() || std::isnan(n->state) || n->state <= 0)
    return 0;
  return static_cast<uint32_t>(n->state);
}

static constexpr uint8_t CMD_LED = 0x01;
static constexpr uint8_t CMD_RELAY = 0x02;
static constexpr uint8_t CMD_INIT = 0x04;
static constexpr uint8_t CMD_STATUS = 0x41;
static constexpr uint8_t CMD_HEARTBEAT = 0x55;
static constexpr uint32_t MCU_LINK_TIMEOUT_MS = 10000;  // 0x41 arrives every ~1 s
static constexpr size_t MAX_DATA = 0x75;

static constexpr uint8_t LED_STATUS = 0x40;
static constexpr uint8_t LED_RELAY = 0x02;
// Timer bar for mounting direction 1, levels 0..4, same pattern as stock.
static constexpr uint8_t LED_BAR[5] = {0x00, 0x20, 0x30, 0x38, 0x3C};

static constexpr uint32_t REFRESH_MS = 30000;
static constexpr uint32_t RELAY_RETRY_MS = 3000;
static constexpr uint32_t SHORT_PRESS_MS = 2000;
// How long a restore waits for the clock (Home Assistant time) before it falls back to the full auto-off.
static constexpr uint32_t RESTORE_WAIT_MS = 120000;

void SwitcherMCU::setup() {
  this->relay_pref_ = global_preferences->make_preference<RelayState>(fnv1_hash("switcher_mcu_relay_v2"), true);
  this->rx_.reserve(160);
  if (this->touch_key_ != nullptr)
    this->touch_key_->add_on_state_callback([this](bool pressed) { this->on_touch_(pressed); });

  // Stock boot sequence: one 0x00 byte, then the init command. 0x01 and 0x02 follow in loop().
  this->write_byte(0x00);
  static const uint8_t INIT_DATA[3] = {0x1E, 0x01, 0x04};
  this->send_frame_(0, CMD_INIT, INIT_DATA, sizeof(INIT_DATA));
}

void SwitcherMCU::dump_config() {
  ESP_LOGCONFIG(TAG, "Switcher MCU link (Nuvoton, UART 38400)");
  LOG_SWITCH("  ", "Relay", this->relay_switch_);
  LOG_BINARY_SENSOR("  ", "Relay actual", this->relay_actual_sensor_);
  LOG_BINARY_SENSOR("  ", "MCU link", this->mcu_link_sensor_);
  LOG_SENSOR("  ", "Power", this->power_sensor_);
  LOG_SENSOR("  ", "Power raw", this->power_raw_sensor_);
  LOG_TEXT_SENSOR("  ", "Off at", this->off_at_sensor_);
}

void SwitcherMCU::send_frame_(uint8_t flag, uint8_t cmd, const uint8_t *data, size_t len) {
  if (len > MAX_DATA)
    return;
  uint8_t buf[MAX_DATA + 11];
  size_t n = 0;
  const uint16_t frame_len = len + 7;
  buf[n++] = 0xFE;
  buf[n++] = 0xF0;
  buf[n++] = frame_len >> 8;
  buf[n++] = frame_len & 0xFF;
  buf[n++] = flag;
  buf[n++] = 0x00;
  buf[n++] = cmd;
  if (len > 0) {
    memcpy(buf + n, data, len);
    n += len;
  }
  uint16_t cs = 0;
  for (size_t i = 2; i < n; i++)
    cs += buf[i];
  buf[n++] = cs >> 8;
  buf[n++] = cs & 0xFF;
  buf[n++] = 0xFE;
  buf[n++] = 0xF1;
  this->write_array(buf, n);
}

void SwitcherMCU::service_uart() {
  uint8_t byte;
  while (this->available() && this->read_byte(&byte)) {
    if (this->rx_.size() >= 256)
      this->rx_.clear();
    this->rx_.push_back(byte);
  }

  while (true) {
    // Resync on the FE F0 header.
    size_t start = 0;
    while (start + 1 < this->rx_.size() && !(this->rx_[start] == 0xFE && this->rx_[start + 1] == 0xF0))
      start++;
    if (start > 0)
      this->rx_.erase(this->rx_.begin(), this->rx_.begin() + start);
    if (this->rx_.size() < 4)
      return;

    const size_t len_field = (this->rx_[2] << 8) | this->rx_[3];
    if (len_field < 7 || len_field - 7 > MAX_DATA) {
      this->rx_.erase(this->rx_.begin(), this->rx_.begin() + 2);
      continue;
    }
    const size_t total = len_field + 4;
    if (this->rx_.size() < total)
      return;

    const uint8_t *f = this->rx_.data();
    uint16_t cs = 0;
    for (size_t i = 2; i < total - 4; i++)
      cs += f[i];
    const uint16_t cs_rx = (f[total - 4] << 8) | f[total - 3];
    if (f[total - 2] != 0xFE || f[total - 1] != 0xF1 || cs != cs_rx) {
      ESP_LOGW(TAG, "Bad frame from MCU, resyncing");
      this->rx_.erase(this->rx_.begin(), this->rx_.begin() + 2);
      continue;
    }

    this->handle_frame_(f[4], f[6], f + 7, total - 11);
    this->rx_.erase(this->rx_.begin(), this->rx_.begin() + total);
  }
}

void SwitcherMCU::handle_frame_(uint8_t flag, uint8_t cmd, const uint8_t *data, size_t len) {
  this->last_frame_ms_ = millis();
  if (flag == 1) {
    // The Nuvoton ACKs 0x02 with the actual relay state (00 off / 01 on).
    if (cmd == CMD_RELAY && len >= 1)
      this->set_actual_(data[0] != 0);
    return;
  }

  switch (cmd) {
    case CMD_STATUS: {
      this->send_ack_(CMD_STATUS);
      if (len < 5)
        return;
      const bool on = data[0] != 0;
      this->set_actual_(on);
      const uint32_t raw = encode_uint32(data[1], data[2], data[3], data[4]);
      // 0xFFFF = no reading in this period: keep the last value.
      if (raw != 0xFFFF && raw != this->last_raw_) {
        this->last_raw_ = raw;
        if (this->power_raw_sensor_ != nullptr)
          this->power_raw_sensor_->publish_state(raw);
      }
      if (this->power_sensor_ != nullptr) {
        // Same as stock: watts = K / raw, and only while the relay is on, so a stale raw never counts as load.
        const bool valid = on && this->last_raw_ != 0 && this->last_raw_ != 0xFFFFFFFF;
        const float watts = valid ? float(this->power_calibration_) / float(this->last_raw_) : 0.0f;
        if (!this->power_sensor_->has_state() || this->power_sensor_->state != watts)
          this->power_sensor_->publish_state(watts);
      }
      break;
    }
    case CMD_HEARTBEAT:
      this->send_ack_(CMD_HEARTBEAT);
      break;
    default:
      ESP_LOGD(TAG, "Unhandled MCU frame: cmd 0x%02X, %u data bytes", cmd, (unsigned) len);
      break;
  }
}

void SwitcherMCU::set_actual_(bool on) {
  this->last_relay_report_ms_ = millis();
  const bool changed = this->relay_actual_ != on;
  this->relay_actual_ = on;
  if (this->relay_actual_sensor_ != nullptr && (changed || !this->relay_actual_sensor_->has_state()))
    this->relay_actual_sensor_->publish_state(on);
}

void SwitcherMCU::send_relay_() {
  // Inverted on the wire: 00 = relay on, 01 = relay off (verified live).
  const uint8_t payload = this->relay_on_ ? 0x00 : 0x01;
  this->send_frame_(0, CMD_RELAY, &payload, 1);
  this->relay_sent_ms_ = millis();
  this->relay_dirty_ = false;
}

void SwitcherMCU::send_leds_(uint8_t mask) {
  this->send_frame_(0, CMD_LED, &mask, 1);
  this->led_sent_ = mask;
}

uint8_t SwitcherMCU::compute_led_mask_() {
  const uint32_t now = millis();
  uint8_t mask = 0;

  bool status_on;
  if (this->setup_mode_) {
    status_on = (now / 125) % 2;
  } else if (!wifi::global_wifi_component->is_connected()) {
    status_on = (now / 250) % 2;
  } else {
    status_on = true;
  }
  if (status_on)
    mask |= LED_STATUS;

  if (this->relay_on_) {
    mask |= LED_RELAY;
    if (this->show_bar_ && this->deadline_ms_ != 0) {
      const int32_t left_s = static_cast<int32_t>(this->deadline_ms_ - now) / 1000;
      uint8_t level = left_s < 2 ? 0 : left_s <= 900 ? 1 : left_s <= 1800 ? 2 : left_s <= 2700 ? 3 : 4;
      mask |= LED_BAR[level];
    }
  }
  return mask;
}

void SwitcherMCU::turn_on_s_(uint32_t seconds, bool show_bar) {
  this->restore_pending_ = false;
  this->relay_on_ = true;
  this->deadline_ms_ = seconds == 0 ? 0 : millis() + seconds * 1000UL;
  if (this->deadline_ms_ == 0 && seconds != 0)
    this->deadline_ms_ = 1;  // 0 means "no deadline"
  this->show_bar_ = show_bar;
  this->relay_dirty_ = true;
  ESP_LOGI(TAG, "Relay ON, auto-off in %u s", (unsigned) seconds);
  this->relay_switch_->publish_state(true);
  this->publish_off_at_();
  this->save_relay_state_();
}

void SwitcherMCU::turn_off_() {
  this->restore_pending_ = false;
  this->relay_on_ = false;
  this->deadline_ms_ = 0;
  this->show_bar_ = false;
  this->relay_dirty_ = true;
  ESP_LOGI(TAG, "Relay OFF");
  this->relay_switch_->publish_state(false);
  this->publish_off_at_();
  this->save_relay_state_();
}

void SwitcherMCU::save_relay_state_() {
  RelayState st{};
  st.on = this->relay_on_;
  st.show_bar = this->show_bar_;
  st.has_deadline = this->relay_on_ && this->deadline_ms_ != 0;
  const uint32_t t = this->epoch_now_();
  if (st.has_deadline && t != 0) {
    const int32_t left_s = static_cast<int32_t>(this->deadline_ms_ - millis()) / 1000;
    st.off_epoch = t + std::max<int32_t>(left_s, 0);
  }
  this->relay_pref_.save(&st);
}

uint32_t SwitcherMCU::epoch_now_() {
#ifdef USE_TIME
  if (this->time_ != nullptr) {
    const time_t t = this->time_->timestamp_now();
    if (t > 1600000000)
      return static_cast<uint32_t>(t);
  }
#endif
  return 0;
}

// Restore with a deadline: turn on only for the time left, once the clock is known.
void SwitcherMCU::finish_restore_() {
  const uint32_t t = this->epoch_now_();
  if (t != 0) {
    if (this->restore_.off_epoch > t) {
      ESP_LOGI(TAG, "Restore: %u s left", (unsigned) (this->restore_.off_epoch - t));
      this->turn_on_s_(this->restore_.off_epoch - t, this->restore_.show_bar);
    } else {
      ESP_LOGI(TAG, "Restore: the off time passed during the power cut, staying off");
      this->restore_pending_ = false;
      this->save_relay_state_();
    }
  } else if (millis() > RESTORE_WAIT_MS) {
    ESP_LOGW(TAG, "Restore: no clock, using the full auto-off");
    this->turn_on_(auto_off_minutes(this->auto_off_number_), false);
  }
}

void SwitcherMCU::set_relay_from_switch(bool on) {
  if (on)
    this->turn_on_(auto_off_minutes(this->auto_off_number_), false);
  else
    this->turn_off_();
}

void SwitcherMCU::on_touch_(bool pressed) {
  const uint32_t now = millis();
  if (static_cast<int32_t>(now - this->touch_ignore_until_ms_) < 0) {
    this->touch_pressed_ = false;
    return;
  }
  if (pressed) {
    this->press_start_ms_ = now;
    this->touch_pressed_ = true;
    return;
  }
  // The initial "not pressed" state published at boot is not a release.
  if (!this->touch_pressed_)
    return;
  this->touch_pressed_ = false;
  const uint32_t held = now - this->press_start_ms_;
  const bool hold_timer_enabled = this->disable_hold_switch_ == nullptr || !this->disable_hold_switch_->state;

  if (held < SHORT_PRESS_MS || !hold_timer_enabled) {
    if (this->relay_on_)
      this->turn_off_();
    else
      this->turn_on_(auto_off_minutes(this->auto_off_number_), false);
    return;
  }
  // Stock gesture: hold s seconds -> min((s - 1) * 15, 60) minutes.
  const uint32_t s = held / 1000;
  const uint32_t minutes = std::min<uint32_t>((s - 1) * 15, 60);
  this->turn_on_(minutes, true);
}

void SwitcherMCU::publish_off_at_() {
  if (this->off_at_sensor_ == nullptr) {
    this->off_at_time_valid_ = this->epoch_now_() != 0;
    return;
  }
  this->off_at_time_valid_ = false;
#ifdef USE_TIME
  if (this->relay_on_ && this->deadline_ms_ != 0 && this->time_ != nullptr) {
    const time_t now = this->time_->timestamp_now();
    if (now > 1600000000) {
      const int32_t left_s = static_cast<int32_t>(this->deadline_ms_ - millis()) / 1000;
      // A float sensor only keeps ~128 s of precision for an epoch, so publish ISO 8601 text.
      ESPTime t = ESPTime::from_epoch_utc(now + std::max<int32_t>(left_s, 0));
      char buf[32];
      t.strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S+00:00");
      this->off_at_sensor_->publish_state(buf);
      this->off_at_time_valid_ = true;
      return;
    }
  }
#endif
  this->off_at_sensor_->publish_state("unknown");
}

void SwitcherMCU::enter_setup_mode() {
#if defined(USE_ESP8266) && defined(USE_CAPTIVE_PORTAL)
  if (this->setup_mode_)
    return;
  ESP_LOGW(TAG, "Entering WiFi setup mode (open AP + captive portal)");
  struct softap_config conf {};
  const std::string ssid = App.get_name();
  const size_t ssid_len = std::min(ssid.size(), sizeof(conf.ssid));
  memcpy(conf.ssid, ssid.c_str(), ssid_len);
  conf.ssid_len = ssid_len;
  conf.channel = wifi_get_channel();
  conf.authmode = AUTH_OPEN;
  conf.max_connection = 4;
  conf.beacon_interval = 100;
  wifi_set_opmode_current(STATIONAP_MODE);
  wifi_softap_set_config_current(&conf);
  captive_portal::global_captive_portal->start();
  this->setup_mode_ = true;
  this->setup_mode_start_ms_ = millis();
  this->setup_saw_disconnect_ = false;
#else
  ESP_LOGW(TAG, "Setup mode needs ESP8266 and captive_portal");
#endif
}

void SwitcherMCU::end_setup_mode_() {
#if defined(USE_ESP8266) && defined(USE_CAPTIVE_PORTAL)
  ESP_LOGI(TAG, "Leaving WiFi setup mode");
  captive_portal::global_captive_portal->end();
  if (wifi::global_wifi_component->is_connected())
    wifi_set_opmode_current(STATION_MODE);
#endif
  this->setup_mode_ = false;
}

void SwitcherMCU::loop() {
  this->service_uart();
  const uint32_t now = millis();

  // A heartbeat shows that the link works. Only a relay report keeps the displayed state current.
  if (this->relay_actual_sensor_ != nullptr && this->relay_actual_sensor_->has_state() &&
      now - this->last_relay_report_ms_ >= MCU_LINK_TIMEOUT_MS)
    this->relay_actual_sensor_->invalidate_state();

  if (this->mcu_link_sensor_ != nullptr) {
    const bool link = this->last_frame_ms_ != 0 && now - this->last_frame_ms_ < MCU_LINK_TIMEOUT_MS;
    // Report "down" only after the first timeout, so a normal boot does not flap.
    if ((link || now > MCU_LINK_TIMEOUT_MS) &&
        (!this->mcu_link_sensor_->has_state() || this->mcu_link_sensor_->state != link)) {
      if (!link)
        ESP_LOGW(TAG, "No frames from the Nuvoton for %u ms", (unsigned) MCU_LINK_TIMEOUT_MS);
      this->mcu_link_sensor_->publish_state(link);
    }
  }

  if (!this->started_) {
    // First loop, after every entity restored its state.
    this->started_ = true;
    bool restore = this->power_on_select_ != nullptr && this->power_on_select_->current_option() == "Restore";
    RelayState saved{};
    const bool on = restore && this->relay_pref_.load(&saved) && saved.on;
    if (on && !saved.has_deadline) {
      this->turn_on_s_(0, false);
    } else if (on && saved.off_epoch == 0) {
      // Saved before the clock was set: the off time is unknown.
      this->turn_on_(auto_off_minutes(this->auto_off_number_), false);
    } else {
      this->relay_on_ = false;
      this->relay_dirty_ = true;
      this->relay_switch_->publish_state(false);
      this->publish_off_at_();
      this->restore_pending_ = on;
      this->restore_ = saved;
    }
  }
  if (this->restore_pending_)
    this->finish_restore_();

  if (this->relay_on_ && this->deadline_ms_ != 0 && static_cast<int32_t>(now - this->deadline_ms_) >= 0) {
    ESP_LOGI(TAG, "Auto-off");
    this->turn_off_();
  }

  // Re-send when the Nuvoton reports a different relay state than commanded.
  if (!this->relay_dirty_ && this->relay_actual_.has_value() && *this->relay_actual_ != this->relay_on_ &&
      now - this->relay_sent_ms_ > RELAY_RETRY_MS) {
    ESP_LOGW(TAG, "Relay mismatch (wanted %s), re-sending", ONOFF(this->relay_on_));
    this->relay_dirty_ = true;
  }

  if (now - this->last_refresh_ms_ >= REFRESH_MS) {
    this->last_refresh_ms_ = now;
    this->relay_dirty_ = true;
    this->led_sent_ = -1;
  }
  if (this->relay_dirty_)
    this->send_relay_();
  const uint8_t mask = this->compute_led_mask_();
  if (mask != this->led_sent_)
    this->send_leds_(mask);

  if (this->relay_on_ && this->deadline_ms_ != 0 && !this->off_at_time_valid_) {
    this->publish_off_at_();
    if (this->off_at_time_valid_)
      this->save_relay_state_();  // now with the off time
  }

  if (this->setup_mode_) {
    const bool connected = wifi::global_wifi_component->is_connected();
    if (!connected)
      this->setup_saw_disconnect_ = true;
    // A save in the portal makes the station reconnect: leave once it is back.
    if ((this->setup_saw_disconnect_ && connected) || now - this->setup_mode_start_ms_ > this->setup_mode_timeout_ms_)
      this->end_setup_mode_();
  }
}

}  // namespace esphome::switcher_mcu
