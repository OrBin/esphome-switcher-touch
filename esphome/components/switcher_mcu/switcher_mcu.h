#pragma once

#include <algorithm>
#include <vector>

#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/number/number.h"
#include "esphome/components/select/select.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/uart/uart.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#ifdef USE_TIME
#include "esphome/components/time/real_time_clock.h"
#endif

namespace esphome::switcher_mcu {

// Link to the Nuvoton N76E003 on UART0, 38400 8N1. See analysis/firmware-notes.md.
// Frame: FE F0 | LEN(2, BE) | FLAG | 00 | CMD | DATA | CS(2, BE) | FE F1
//   LEN = total length - 4, FLAG 0 = request / 1 = ACK, CS = 16-bit sum of LEN..DATA.
class SwitcherMCU : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_touch_key(binary_sensor::BinarySensor *key) { this->touch_key_ = key; }
  void set_auto_off_number(number::Number *n) { this->auto_off_number_ = n; }
  void set_power_on_select(select::Select *s) { this->power_on_select_ = s; }
  void set_disable_hold_switch(switch_::Switch *s) { this->disable_hold_switch_ = s; }
  void set_setup_mode_timeout(uint32_t ms) { this->setup_mode_timeout_ms_ = ms; }
#ifdef USE_TIME
  void set_time(time::RealTimeClock *t) { this->time_ = t; }
#endif
  void set_relay_switch(switch_::Switch *s) { this->relay_switch_ = s; }
  void set_relay_actual_sensor(binary_sensor::BinarySensor *s) { this->relay_actual_sensor_ = s; }
  void set_mcu_link_sensor(binary_sensor::BinarySensor *s) { this->mcu_link_sensor_ = s; }
  void set_power_raw_sensor(sensor::Sensor *s) { this->power_raw_sensor_ = s; }
  void set_power_sensor(sensor::Sensor *s) { this->power_sensor_ = s; }
  void set_power_calibration(uint32_t k) { this->power_calibration_ = k; }
  void set_off_at_sensor(text_sensor::TextSensor *s) { this->off_at_sensor_ = s; }

  // Called from the relay switch entity (Home Assistant).
  void set_relay_from_switch(bool on);
  // Timed on from Home Assistant (1-240 min); shows the LED bar like the hold gesture.
  void turn_on_for(int32_t minutes) { this->turn_on_(std::clamp<int32_t>(minutes, 1, 240), true); }
  // Reads and answers pending Nuvoton frames. Also called from ota on_progress, because the
  // OTA receive loop blocks loop() and the Nuvoton resets the ESP after ~10-20 s without ACKs.
  void service_uart();
  // Opens an extra open AP with the captive portal, next to the station connection.
  // Closes after setup_mode_timeout, or shortly after the station connects to a network saved there.
  void enter_setup_mode();
  bool in_setup_mode() const { return this->setup_mode_; }
  // Ignore the touch pad while its IC is reset (the reset glitches the pad output).
  void suppress_touch(uint32_t ms) { this->touch_ignore_until_ms_ = millis() + ms; }
  bool touch_suppressed() const { return static_cast<int32_t>(millis() - this->touch_ignore_until_ms_) < 0; }

 protected:
  void send_frame_(uint8_t flag, uint8_t cmd, const uint8_t *data, size_t len);
  void handle_frame_(uint8_t flag, uint8_t cmd, const uint8_t *data, size_t len);
  void send_ack_(uint8_t cmd) { this->send_frame_(1, cmd, nullptr, 0); }
  void send_relay_();
  void send_leds_(uint8_t mask);
  uint8_t compute_led_mask_();

  void turn_on_(uint32_t minutes, bool show_bar) { this->turn_on_s_(minutes * 60, show_bar); }
  void turn_on_s_(uint32_t seconds, bool show_bar);
  // Unix time, or 0 while the clock is not set.
  uint32_t epoch_now_();
  void finish_restore_();
  void turn_off_();
  void on_touch_(bool pressed);
  void set_actual_(bool on);
  void publish_off_at_();
  void save_relay_state_();
  void end_setup_mode_();

  binary_sensor::BinarySensor *touch_key_{nullptr};
  number::Number *auto_off_number_{nullptr};
  select::Select *power_on_select_{nullptr};
  switch_::Switch *disable_hold_switch_{nullptr};
#ifdef USE_TIME
  time::RealTimeClock *time_{nullptr};
#endif
  switch_::Switch *relay_switch_{nullptr};
  binary_sensor::BinarySensor *relay_actual_sensor_{nullptr};
  binary_sensor::BinarySensor *mcu_link_sensor_{nullptr};
  sensor::Sensor *power_raw_sensor_{nullptr};
  sensor::Sensor *power_sensor_{nullptr};
  uint32_t power_calibration_{0};
  text_sensor::TextSensor *off_at_sensor_{nullptr};

  std::vector<uint8_t> rx_;
  bool started_{false};
  bool relay_on_{false};
  optional<bool> relay_actual_{};
  uint32_t last_relay_report_ms_{0};
  uint32_t relay_sent_ms_{0};
  bool relay_dirty_{true};
  uint32_t deadline_ms_{0};  // 0 = no auto-off
  bool show_bar_{false};
  int16_t led_sent_{-1};
  uint32_t last_refresh_ms_{0};
  uint32_t press_start_ms_{0};
  bool touch_pressed_{false};
  uint32_t touch_ignore_until_ms_{0};
  bool off_at_time_valid_{false};
  uint32_t last_raw_{0xFFFFFFFF};
  uint32_t last_frame_ms_{0};

  // Saved relay state. off_epoch lets a restore keep the original off time across a power cut.
  struct RelayState {
    uint8_t on;
    uint8_t show_bar;
    uint8_t has_deadline;
    uint8_t reserved;
    uint32_t off_epoch;  // 0 = unknown (no clock when saved)
  };
  bool restore_pending_{false};
  RelayState restore_{};

  bool setup_mode_{false};
  uint32_t setup_mode_timeout_ms_{600000};
  uint32_t setup_mode_start_ms_{0};
  bool setup_saw_disconnect_{false};
  ESPPreferenceObject relay_pref_;
};

class SwitcherRelay : public switch_::Switch, public Parented<SwitcherMCU> {
 protected:
  void write_state(bool state) override { this->parent_->set_relay_from_switch(state); }
};

}  // namespace esphome::switcher_mcu
