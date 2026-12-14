import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.components import binary_sensor, sensor, spi, text_sensor
from esphome.const import (
    CONF_ID,
    DEVICE_CLASS_CONNECTIVITY,
    DEVICE_CLASS_CURRENT,
    DEVICE_CLASS_DURATION,
    DEVICE_CLASS_ENERGY,
    DEVICE_CLASS_FREQUENCY,
    DEVICE_CLASS_POWER,
    DEVICE_CLASS_POWER_FACTOR,
    DEVICE_CLASS_REACTIVE_POWER,
    DEVICE_CLASS_SIGNAL_STRENGTH,
    DEVICE_CLASS_TEMPERATURE,
    DEVICE_CLASS_VOLTAGE,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_AMPERE,
    UNIT_CELSIUS,
    UNIT_DECIBEL_MILLIWATT,
    UNIT_EMPTY,
    UNIT_HERTZ,
    UNIT_KILOWATT_HOURS,
    UNIT_SECOND,
    UNIT_VOLT,
    UNIT_VOLT_AMPS_REACTIVE,
    UNIT_WATT,
)

AUTO_LOAD = ["sensor", "text_sensor", "binary_sensor"]
DEPENDENCIES = ["spi"]
CODEOWNERS = ["@mirtek"]

mirtek_ns = cg.esphome_ns.namespace("mirtek")
MirtekComponent = mirtek_ns.class_("MirtekComponent", cg.PollingComponent, spi.SPIDevice)

CONF_METER_ADDRESS = "meter_address"
CONF_GDO0_PIN = "gdo0_pin"
CONF_POLL_GAP = "poll_gap"
CONF_RETRIES = "retries"

SENSOR_DEFS = {
    "total_energy": dict(
        unit_of_measurement=UNIT_KILOWATT_HOURS,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_ENERGY,
        state_class=STATE_CLASS_TOTAL_INCREASING,
        icon="mdi:counter",
    ),
    "tariff1": dict(
        unit_of_measurement=UNIT_KILOWATT_HOURS,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_ENERGY,
        state_class=STATE_CLASS_TOTAL_INCREASING,
        icon="mdi:counter",
    ),
    "tariff2": dict(
        unit_of_measurement=UNIT_KILOWATT_HOURS,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_ENERGY,
        state_class=STATE_CLASS_TOTAL_INCREASING,
        icon="mdi:counter",
    ),
    "active_power": dict(
        unit_of_measurement=UNIT_WATT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash",
    ),
    "reactive_power": dict(
        unit_of_measurement=UNIT_VOLT_AMPS_REACTIVE,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_REACTIVE_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash-outline",
    ),
    "frequency": dict(
        unit_of_measurement=UNIT_HERTZ,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_FREQUENCY,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:sine-wave",
    ),
    "cos_phi": dict(
        unit_of_measurement=UNIT_EMPTY,
        accuracy_decimals=3,
        device_class=DEVICE_CLASS_POWER_FACTOR,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:angle-acute",
    ),
    "voltage_l1": dict(
        unit_of_measurement=UNIT_VOLT,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_VOLTAGE,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash",
    ),
    "voltage_l2": dict(
        unit_of_measurement=UNIT_VOLT,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_VOLTAGE,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash",
    ),
    "voltage_l3": dict(
        unit_of_measurement=UNIT_VOLT,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_VOLTAGE,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash",
    ),
    "current_l1": dict(
        unit_of_measurement=UNIT_AMPERE,
        accuracy_decimals=3,
        device_class=DEVICE_CLASS_CURRENT,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:current-ac",
    ),
    "current_l2": dict(
        unit_of_measurement=UNIT_AMPERE,
        accuracy_decimals=3,
        device_class=DEVICE_CLASS_CURRENT,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:current-ac",
    ),
    "current_l3": dict(
        unit_of_measurement=UNIT_AMPERE,
        accuracy_decimals=3,
        device_class=DEVICE_CLASS_CURRENT,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:current-ac",
    ),
    "phase_power_l1": dict(
        unit_of_measurement=UNIT_WATT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash",
    ),
    "phase_power_l2": dict(
        unit_of_measurement=UNIT_WATT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash",
    ),
    "phase_power_l3": dict(
        unit_of_measurement=UNIT_WATT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash",
    ),
    "phase_reactive_power_l1": dict(
        unit_of_measurement=UNIT_VOLT_AMPS_REACTIVE,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_REACTIVE_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash-outline",
    ),
    "phase_reactive_power_l2": dict(
        unit_of_measurement=UNIT_VOLT_AMPS_REACTIVE,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_REACTIVE_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash-outline",
    ),
    "phase_reactive_power_l3": dict(
        unit_of_measurement=UNIT_VOLT_AMPS_REACTIVE,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_REACTIVE_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:flash-outline",
    ),
    "phase_cos_l1": dict(
        unit_of_measurement=UNIT_EMPTY,
        accuracy_decimals=3,
        device_class=DEVICE_CLASS_POWER_FACTOR,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:angle-acute",
    ),
    "phase_cos_l2": dict(
        unit_of_measurement=UNIT_EMPTY,
        accuracy_decimals=3,
        device_class=DEVICE_CLASS_POWER_FACTOR,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:angle-acute",
    ),
    "phase_cos_l3": dict(
        unit_of_measurement=UNIT_EMPTY,
        accuracy_decimals=3,
        device_class=DEVICE_CLASS_POWER_FACTOR,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:angle-acute",
    ),
    "meter_temperature": dict(
        unit_of_measurement=UNIT_CELSIUS,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_TEMPERATURE,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:thermometer",
    ),
    "rssi": dict(
        unit_of_measurement=UNIT_DECIBEL_MILLIWATT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_SIGNAL_STRENGTH,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:signal",
    ),
    "lqi": dict(
        unit_of_measurement=UNIT_EMPTY,
        accuracy_decimals=0,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:signal-variant",
    ),
    "board_id": dict(
        unit_of_measurement=UNIT_EMPTY,
        accuracy_decimals=0,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:chip",
    ),
    "group": dict(
        unit_of_measurement=UNIT_EMPTY,
        accuracy_decimals=0,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:group",
    ),
    "uptime": dict(
        unit_of_measurement=UNIT_SECOND,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_DURATION,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:clock-outline",
    ),
    "sleep_time": dict(
        unit_of_measurement=UNIT_SECOND,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_DURATION,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:sleep",
    ),
    "battery_voltage": dict(
        unit_of_measurement=UNIT_VOLT,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_VOLTAGE,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:battery",
    ),
    "channel": dict(
        unit_of_measurement=UNIT_EMPTY,
        accuracy_decimals=0,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:radio-tower",
    ),
}

TEXT_SENSORS = [
    "meter_time",
    "meter_role",
    "last_error",
    "relay_state",
    "seal_state",
    "firmware_version",
    "firmware_crc",
    "uart_modules",
]

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(MirtekComponent),
        cv.Required(CONF_GDO0_PIN): pins.gpio_input_pin_schema,
        cv.Required(CONF_METER_ADDRESS): cv.int_range(min=1, max=65000),
        cv.Optional(CONF_POLL_GAP, default="1000ms"): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_RETRIES, default=3): cv.int_range(min=1, max=5),
        **{cv.Optional(key): sensor.sensor_schema(**cfg) for key, cfg in SENSOR_DEFS.items()},
        **{cv.Optional(key): text_sensor.text_sensor_schema() for key in TEXT_SENSORS},
        cv.Optional("meter_online"): binary_sensor.binary_sensor_schema(
            device_class=DEVICE_CLASS_CONNECTIVITY
        ),
        cv.Optional("is_100a"): binary_sensor.binary_sensor_schema(),
    }
).extend(spi.spi_device_schema(cs_pin_required=True, default_data_rate=4_000_000, default_mode="MODE0"))
CONFIG_SCHEMA = CONFIG_SCHEMA.extend(cv.polling_component_schema("300s"))


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    cg.add(var.set_meter_address(config[CONF_METER_ADDRESS]))
    await spi.register_spi_device(var, config)
    cg.add(var.set_gdo0_pin(await cg.gpio_pin_expression(config[CONF_GDO0_PIN])))
    cg.add(var.set_poll_gap(config[CONF_POLL_GAP]))
    cg.add(var.set_retries(config[CONF_RETRIES]))

    if "total_energy" in config:
        cg.add(var.set_total_energy(await sensor.new_sensor(config["total_energy"])))
    if "tariff1" in config:
        cg.add(var.set_tariff1(await sensor.new_sensor(config["tariff1"])))
    if "tariff2" in config:
        cg.add(var.set_tariff2(await sensor.new_sensor(config["tariff2"])))
    if "active_power" in config:
        cg.add(var.set_active_power(await sensor.new_sensor(config["active_power"])))
    if "reactive_power" in config:
        cg.add(var.set_reactive_power(await sensor.new_sensor(config["reactive_power"])))
    if "frequency" in config:
        cg.add(var.set_frequency(await sensor.new_sensor(config["frequency"])))
    if "cos_phi" in config:
        cg.add(var.set_cos_phi(await sensor.new_sensor(config["cos_phi"])))
    if "voltage_l1" in config:
        cg.add(var.set_voltage_l1(await sensor.new_sensor(config["voltage_l1"])))
    if "voltage_l2" in config:
        cg.add(var.set_voltage_l2(await sensor.new_sensor(config["voltage_l2"])))
    if "voltage_l3" in config:
        cg.add(var.set_voltage_l3(await sensor.new_sensor(config["voltage_l3"])))
    if "current_l1" in config:
        cg.add(var.set_current_l1(await sensor.new_sensor(config["current_l1"])))
    if "current_l2" in config:
        cg.add(var.set_current_l2(await sensor.new_sensor(config["current_l2"])))
    if "current_l3" in config:
        cg.add(var.set_current_l3(await sensor.new_sensor(config["current_l3"])))
    if "phase_power_l1" in config:
        cg.add(var.set_phase_power_l1(await sensor.new_sensor(config["phase_power_l1"])))
    if "phase_power_l2" in config:
        cg.add(var.set_phase_power_l2(await sensor.new_sensor(config["phase_power_l2"])))
    if "phase_power_l3" in config:
        cg.add(var.set_phase_power_l3(await sensor.new_sensor(config["phase_power_l3"])))
    if "phase_reactive_power_l1" in config:
        cg.add(
            var.set_phase_reactive_power_l1(
                await sensor.new_sensor(config["phase_reactive_power_l1"])
            )
        )
    if "phase_reactive_power_l2" in config:
        cg.add(
            var.set_phase_reactive_power_l2(
                await sensor.new_sensor(config["phase_reactive_power_l2"])
            )
        )
    if "phase_reactive_power_l3" in config:
        cg.add(
            var.set_phase_reactive_power_l3(
                await sensor.new_sensor(config["phase_reactive_power_l3"])
            )
        )
    if "phase_cos_l1" in config:
        cg.add(var.set_phase_cos_l1(await sensor.new_sensor(config["phase_cos_l1"])))
    if "phase_cos_l2" in config:
        cg.add(var.set_phase_cos_l2(await sensor.new_sensor(config["phase_cos_l2"])))
    if "phase_cos_l3" in config:
        cg.add(var.set_phase_cos_l3(await sensor.new_sensor(config["phase_cos_l3"])))
    if "meter_temperature" in config:
        cg.add(var.set_meter_temperature(await sensor.new_sensor(config["meter_temperature"])))
    if "rssi" in config:
        cg.add(var.set_rssi(await sensor.new_sensor(config["rssi"])))
    if "lqi" in config:
        cg.add(var.set_lqi(await sensor.new_sensor(config["lqi"])))
    if "board_id" in config:
        cg.add(var.set_board_id(await sensor.new_sensor(config["board_id"])))
    if "group" in config:
        cg.add(var.set_group(await sensor.new_sensor(config["group"])))
    if "uptime" in config:
        cg.add(var.set_uptime(await sensor.new_sensor(config["uptime"])))
    if "sleep_time" in config:
        cg.add(var.set_sleep_time(await sensor.new_sensor(config["sleep_time"])))
    if "battery_voltage" in config:
        cg.add(var.set_battery_voltage(await sensor.new_sensor(config["battery_voltage"])))
    if "channel" in config:
        cg.add(var.set_channel(await sensor.new_sensor(config["channel"])))

    if "meter_time" in config:
        cg.add(var.set_meter_time(await text_sensor.new_text_sensor(config["meter_time"])))
    if "meter_role" in config:
        cg.add(var.set_meter_role(await text_sensor.new_text_sensor(config["meter_role"])))
    if "last_error" in config:
        cg.add(var.set_last_error(await text_sensor.new_text_sensor(config["last_error"])))
    if "relay_state" in config:
        cg.add(var.set_relay_state(await text_sensor.new_text_sensor(config["relay_state"])))
    if "seal_state" in config:
        cg.add(var.set_seal_state(await text_sensor.new_text_sensor(config["seal_state"])))
    if "firmware_version" in config:
        cg.add(var.set_firmware_version(await text_sensor.new_text_sensor(config["firmware_version"])))
    if "firmware_crc" in config:
        cg.add(var.set_firmware_crc(await text_sensor.new_text_sensor(config["firmware_crc"])))
    if "uart_modules" in config:
        cg.add(var.set_uart_modules(await text_sensor.new_text_sensor(config["uart_modules"])))

    if "meter_online" in config:
        cg.add(var.set_meter_online(await binary_sensor.new_binary_sensor(config["meter_online"])))
    if "is_100a" in config:
        cg.add(var.set_is_100a(await binary_sensor.new_binary_sensor(config["is_100a"])))
