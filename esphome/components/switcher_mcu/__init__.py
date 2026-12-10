import esphome.codegen as cg
from esphome.components import binary_sensor, number, select, sensor, switch, text_sensor, uart
from esphome.components import time as time_
import esphome.config_validation as cv
from esphome.const import (
    CONF_ID,
    CONF_TIME_ID,
    DEVICE_CLASS_CONNECTIVITY,
    DEVICE_CLASS_POWER,
    DEVICE_CLASS_TIMESTAMP,
    UNIT_WATT,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
)

DEPENDENCIES = ["uart", "wifi"]
AUTO_LOAD = ["binary_sensor", "sensor", "switch", "text_sensor"]

CONF_TOUCH_PAD = "touch_pad"
CONF_AUTO_OFF_MINUTES = "auto_off_minutes"
CONF_POWER_ON_STATE = "power_on_state"
CONF_DISABLE_HOLD_TIMER = "disable_hold_timer"
CONF_RELAY = "relay"
CONF_RELAY_ACTUAL = "relay_actual"
CONF_POWER_RAW = "power_raw"
CONF_POWER = "power"
CONF_POWER_CALIBRATION = "power_calibration"
CONF_MCU_LINK = "mcu_link"
CONF_OFF_AT = "off_at"
CONF_SETUP_MODE_TIMEOUT = "setup_mode_timeout"

switcher_mcu_ns = cg.esphome_ns.namespace("switcher_mcu")
SwitcherMCU = switcher_mcu_ns.class_("SwitcherMCU", cg.Component, uart.UARTDevice)
SwitcherRelay = switcher_mcu_ns.class_(
    "SwitcherRelay", switch.Switch, cg.Parented.template(SwitcherMCU)
)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(SwitcherMCU),
            cv.Required(CONF_TOUCH_PAD): cv.use_id(binary_sensor.BinarySensor),
            cv.Required(CONF_AUTO_OFF_MINUTES): cv.use_id(number.Number),
            cv.Required(CONF_POWER_ON_STATE): cv.use_id(select.Select),
            cv.Required(CONF_DISABLE_HOLD_TIMER): cv.use_id(switch.Switch),
            cv.Optional(CONF_TIME_ID): cv.use_id(time_.RealTimeClock),
            cv.Optional(
                CONF_SETUP_MODE_TIMEOUT, default="10min"
            ): cv.positive_time_period_milliseconds,
            cv.Required(CONF_RELAY): switch.switch_schema(
                SwitcherRelay, default_restore_mode="DISABLED", icon="mdi:water-boiler"
            ),
            cv.Optional(CONF_RELAY_ACTUAL): binary_sensor.binary_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
                device_class=DEVICE_CLASS_POWER,
            ),
            cv.Optional(CONF_MCU_LINK): binary_sensor.binary_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
                device_class=DEVICE_CLASS_CONNECTIVITY,
            ),
            cv.Optional(CONF_POWER): sensor.sensor_schema(
                unit_of_measurement=UNIT_WATT,
                accuracy_decimals=0,
                device_class=DEVICE_CLASS_POWER,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            # Factory calibration K from the stock settings: watts = K / raw.
            cv.Optional(CONF_POWER_CALIBRATION): cv.int_range(min=1),
            cv.Optional(CONF_POWER_RAW): sensor.sensor_schema(
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_OFF_AT): text_sensor.text_sensor_schema(
                device_class=DEVICE_CLASS_TIMESTAMP,
            ),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(uart.UART_DEVICE_SCHEMA)
    .add_extra(cv.has_none_or_all_keys(CONF_POWER, CONF_POWER_CALIBRATION))
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "switcher_mcu", baud_rate=38400, require_tx=True, require_rx=True
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)

    cg.add(var.set_touch_key(await cg.get_variable(config[CONF_TOUCH_PAD])))
    cg.add(var.set_auto_off_number(await cg.get_variable(config[CONF_AUTO_OFF_MINUTES])))
    cg.add(var.set_power_on_select(await cg.get_variable(config[CONF_POWER_ON_STATE])))
    cg.add(var.set_disable_hold_switch(await cg.get_variable(config[CONF_DISABLE_HOLD_TIMER])))
    cg.add(var.set_setup_mode_timeout(config[CONF_SETUP_MODE_TIMEOUT]))
    if CONF_TIME_ID in config:
        cg.add(var.set_time(await cg.get_variable(config[CONF_TIME_ID])))

    relay = await switch.new_switch(config[CONF_RELAY])
    await cg.register_parented(relay, config[CONF_ID])
    cg.add(var.set_relay_switch(relay))

    if CONF_RELAY_ACTUAL in config:
        cg.add(var.set_relay_actual_sensor(await binary_sensor.new_binary_sensor(config[CONF_RELAY_ACTUAL])))
    if CONF_MCU_LINK in config:
        cg.add(var.set_mcu_link_sensor(await binary_sensor.new_binary_sensor(config[CONF_MCU_LINK])))
    if CONF_POWER in config:
        cg.add(var.set_power_sensor(await sensor.new_sensor(config[CONF_POWER])))
        cg.add(var.set_power_calibration(config[CONF_POWER_CALIBRATION]))
    if CONF_POWER_RAW in config:
        cg.add(var.set_power_raw_sensor(await sensor.new_sensor(config[CONF_POWER_RAW])))
    if CONF_OFF_AT in config:
        cg.add(var.set_off_at_sensor(await text_sensor.new_text_sensor(config[CONF_OFF_AT])))
