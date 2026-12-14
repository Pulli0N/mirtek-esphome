#pragma once

#include "esphome/core/component.h"
#include "esphome/core/gpio.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/spi/spi.h"
#include "esphome/components/text_sensor/text_sensor.h"

#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

namespace esphome {
namespace mirtek {

struct PollResult {
  bool online{false};
  uint8_t last_error{0};

  uint8_t role{0};
  bool three_phase{true};

  bool have_time{false};
  uint8_t sec{0}, minute{0}, hour{0}, weekday{0}, day{0}, month{0}, year{0};

  bool have_energy{false};
  uint8_t dot{2};
  uint8_t tariff_count{1};
  uint32_t sum_raw{0}, t1_raw{0}, t2_raw{0};
  uint8_t cfg{0};

  bool have_instant{false};
  int32_t p_raw{0};      // W
  int32_t q_raw{0};      // var
  int32_t freq_raw{0};   // 0.01 Hz
  int32_t cos_raw{0};    // 0.001
  int32_t v_raw[3]{0, 0, 0};  // 0.01 V
  int32_t i_raw[3]{0, 0, 0};  // 0.001 A

  bool have_phases{false};
  int32_t ph_cos[3]{0, 0, 0};  // 0.001
  int32_t ph_p[3]{0, 0, 0};    // W
  int32_t ph_q[3]{0, 0, 0};    // var
  int32_t ph_s[3]{0, 0, 0};    // VA
  int32_t temperature{0};      // C

  bool have_config{false};
  uint8_t relay_present{0}, relay_type{0}, relay_status{0};
  uint8_t seal_present{0}, seal_status{0};
  uint8_t battery_full{0}, battery_left{0};

  bool have_info{false};
  uint8_t board_id{0};
  uint8_t fw_major{0}, fw_minor{0};
  uint16_t fw_crc{0};
  uint32_t uptime{0}, sleep_time{0};
  uint8_t group{0};
  uint8_t flags{0};
  uint8_t uart[4]{0, 0, 0, 0};
  uint16_t battery_mv{0};
  bool have_battery{false};

  int rssi{0};
  uint8_t lqi{0};
  uint32_t duration_ms{0};
  uint8_t channel{20};
};

class MirtekComponent : public PollingComponent,
                        public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST, spi::CLOCK_POLARITY_LOW,
                                              spi::CLOCK_PHASE_LEADING, spi::DATA_RATE_4MHZ> {
 public:
  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  void set_meter_address(uint16_t addr) { this->meter_address_ = addr; }
  void set_gdo0_pin(GPIOPin *pin) { this->gdo0_pin_ = pin; }
  void set_poll_gap(uint32_t gap) { this->poll_gap_ = gap; }
  void set_retries(uint8_t retries) { this->retries_ = retries; }

  void request_poll() { this->poll_requested_ = true; }

#define MIRTEK_SENSOR_SETTER(name) \
  void set_##name(sensor::Sensor *s) { this->name##_ = s; }
  MIRTEK_SENSOR_SETTER(total_energy)
  MIRTEK_SENSOR_SETTER(tariff1)
  MIRTEK_SENSOR_SETTER(tariff2)
  MIRTEK_SENSOR_SETTER(active_power)
  MIRTEK_SENSOR_SETTER(reactive_power)
  MIRTEK_SENSOR_SETTER(frequency)
  MIRTEK_SENSOR_SETTER(cos_phi)
  MIRTEK_SENSOR_SETTER(voltage_l1)
  MIRTEK_SENSOR_SETTER(voltage_l2)
  MIRTEK_SENSOR_SETTER(voltage_l3)
  MIRTEK_SENSOR_SETTER(current_l1)
  MIRTEK_SENSOR_SETTER(current_l2)
  MIRTEK_SENSOR_SETTER(current_l3)
  MIRTEK_SENSOR_SETTER(phase_power_l1)
  MIRTEK_SENSOR_SETTER(phase_power_l2)
  MIRTEK_SENSOR_SETTER(phase_power_l3)
  MIRTEK_SENSOR_SETTER(phase_reactive_power_l1)
  MIRTEK_SENSOR_SETTER(phase_reactive_power_l2)
  MIRTEK_SENSOR_SETTER(phase_reactive_power_l3)
  MIRTEK_SENSOR_SETTER(phase_cos_l1)
  MIRTEK_SENSOR_SETTER(phase_cos_l2)
  MIRTEK_SENSOR_SETTER(phase_cos_l3)
  MIRTEK_SENSOR_SETTER(meter_temperature)
  MIRTEK_SENSOR_SETTER(rssi)
  MIRTEK_SENSOR_SETTER(lqi)
  MIRTEK_SENSOR_SETTER(board_id)
  MIRTEK_SENSOR_SETTER(group)
  MIRTEK_SENSOR_SETTER(uptime)
  MIRTEK_SENSOR_SETTER(sleep_time)
  MIRTEK_SENSOR_SETTER(battery_voltage)
  MIRTEK_SENSOR_SETTER(channel)
#undef MIRTEK_SENSOR_SETTER

  void set_meter_time(text_sensor::TextSensor *s) { this->meter_time_ = s; }
  void set_meter_role(text_sensor::TextSensor *s) { this->meter_role_ = s; }
  void set_last_error(text_sensor::TextSensor *s) { this->last_error_ = s; }
  void set_relay_state(text_sensor::TextSensor *s) { this->relay_state_ = s; }
  void set_seal_state(text_sensor::TextSensor *s) { this->seal_state_ = s; }
  void set_firmware_version(text_sensor::TextSensor *s) { this->firmware_version_ = s; }
  void set_firmware_crc(text_sensor::TextSensor *s) { this->firmware_crc_ = s; }
  void set_uart_modules(text_sensor::TextSensor *s) { this->uart_modules_ = s; }
  void set_meter_online(binary_sensor::BinarySensor *s) { this->meter_online_ = s; }
  void set_is_100a(binary_sensor::BinarySensor *s) { this->is_100a_ = s; }

 protected:
  enum RxResult : uint8_t {
    RX_OK = 0,
    RX_TIMEOUT,
    RX_INCOMPLETE,
    RX_BAD_CRC,
    RX_BAD_CMD,
    RX_FOREIGN,
  };

  struct Packet {
    uint8_t b[64];
    uint8_t len{0};
    bool crc_ok{false};
  };

  static void task_trampoline_(void *arg);
  void task_loop_();

  bool radio_init_();
  void radio_send_(const uint8_t *packet, uint8_t len);
  uint8_t radio_receive_(uint8_t *buf);
  bool check_receive_();

  void write_reg_(uint8_t addr, uint8_t value);
  uint8_t read_reg_(uint8_t addr);
  uint8_t read_status_(uint8_t addr);
  void strobe_(uint8_t cmd);
  void write_burst_(uint8_t addr, const uint8_t *buf, uint8_t len);
  void read_burst_(uint8_t addr, uint8_t *buf, uint8_t len);

  uint8_t build_request_(uint8_t cmd, const uint8_t *data, uint8_t data_len, uint8_t *out);
  RxResult receive_response_(uint8_t expected_cmd, Packet &packet, uint32_t timeout_ms);
  RxResult query_(uint8_t cmd, const uint8_t *data, uint8_t data_len, Packet &packet);
  bool ask_(uint8_t cmd, const uint8_t *data, uint8_t data_len, Packet &packet);
  void wake_meter_();
  bool probe_channel_();
  void load_channel_();
  void save_channel_();

  bool do_poll_(PollResult &result);
  void parse_datetime_(const Packet &packet, PollResult &result);
  void parse_readings_(const Packet &packet, PollResult &result);
  void parse_instant_(const Packet &packet, PollResult &result);
  void parse_phases_(const Packet &packet, PollResult &result);
  void parse_config_(const Packet &packet, PollResult &result);
  void parse_getinfo_(const Packet &packet, PollResult &result);

  void publish_(const PollResult &result);

  static const char *rx_text_(uint8_t result);
  static const char *role_name_(uint8_t role);
  static bool role_is_three_phase_(uint8_t role);
  static const char *seal_text_(uint8_t status);

  uint16_t meter_address_{0};
  GPIOPin *gdo0_pin_{nullptr};
  uint32_t poll_gap_{1000};
  uint8_t retries_{3};
  uint32_t response_timeout_ms_{500};
  uint8_t scan_ch_{20};      // текущий канал при автопоиске
  uint8_t scan_idx_{3};      // позиция в таблице каналов (3 = канал 20)
  bool scan_locked_{false}; // канал найден — сканирование остановлено
  ESPPreferenceObject channel_pref_;

  bool radio_ok_{false};
  uint8_t cc1101_version_{0};
  uint8_t last_rssi_raw_{0};
  uint8_t last_lqi_{0};
  uint8_t last_rx_error_{RX_TIMEOUT};

  std::atomic<bool> poll_requested_{false};
  QueueHandle_t queue_{nullptr};
  TaskHandle_t task_{nullptr};

  sensor::Sensor *total_energy_{nullptr};
  sensor::Sensor *tariff1_{nullptr};
  sensor::Sensor *tariff2_{nullptr};
  sensor::Sensor *active_power_{nullptr};
  sensor::Sensor *reactive_power_{nullptr};
  sensor::Sensor *frequency_{nullptr};
  sensor::Sensor *cos_phi_{nullptr};
  sensor::Sensor *voltage_l1_{nullptr};
  sensor::Sensor *voltage_l2_{nullptr};
  sensor::Sensor *voltage_l3_{nullptr};
  sensor::Sensor *current_l1_{nullptr};
  sensor::Sensor *current_l2_{nullptr};
  sensor::Sensor *current_l3_{nullptr};
  sensor::Sensor *phase_power_l1_{nullptr};
  sensor::Sensor *phase_power_l2_{nullptr};
  sensor::Sensor *phase_power_l3_{nullptr};
  sensor::Sensor *phase_reactive_power_l1_{nullptr};
  sensor::Sensor *phase_reactive_power_l2_{nullptr};
  sensor::Sensor *phase_reactive_power_l3_{nullptr};
  sensor::Sensor *phase_cos_l1_{nullptr};
  sensor::Sensor *phase_cos_l2_{nullptr};
  sensor::Sensor *phase_cos_l3_{nullptr};
  sensor::Sensor *meter_temperature_{nullptr};
  sensor::Sensor *rssi_{nullptr};
  sensor::Sensor *lqi_{nullptr};
  sensor::Sensor *board_id_{nullptr};
  sensor::Sensor *group_{nullptr};
  sensor::Sensor *uptime_{nullptr};
  sensor::Sensor *sleep_time_{nullptr};
  sensor::Sensor *battery_voltage_{nullptr};
  sensor::Sensor *channel_{nullptr};

  text_sensor::TextSensor *meter_time_{nullptr};
  text_sensor::TextSensor *meter_role_{nullptr};
  text_sensor::TextSensor *last_error_{nullptr};
  text_sensor::TextSensor *relay_state_{nullptr};
  text_sensor::TextSensor *seal_state_{nullptr};
  text_sensor::TextSensor *firmware_version_{nullptr};
  text_sensor::TextSensor *firmware_crc_{nullptr};
  text_sensor::TextSensor *uart_modules_{nullptr};
  binary_sensor::BinarySensor *meter_online_{nullptr};
  binary_sensor::BinarySensor *is_100a_{nullptr};
};

}  // namespace mirtek
}  // namespace esphome
