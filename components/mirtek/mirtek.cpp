#include "mirtek.h"

#include "esphome/core/log.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace esphome {
namespace mirtek {

static const char *const TAG = "mirtek";

static const uint8_t RF_SETTINGS[] = {
    0x0D, 0x2E, 0x06, 0x4F, 0xD3, 0x91, 0x3C, 0x00, 0x41, 0x00, 0x14, 0x0F,
    0x00, 0x10, 0x8B, 0x54, 0xD9, 0x83, 0x13, 0xD2, 0xAA, 0x31, 0x07, 0x0C,
    0x08, 0x16, 0x6C, 0x03, 0x40, 0x91, 0x87, 0x6B, 0xF8, 0x56, 0x10, 0xE9,
    0x2A, 0x00, 0x1F, 0x41, 0x00, 0x59, 0x59, 0x3F, 0x81, 0x35, 0x09,
};

/* Каналы, на которых работает сеть Миртек: сетка пульта ±1 канал
   (фильтр CC1101 шириной ~80 кГц захватывает соседний канал). */
static const uint8_t SCAN_CH[] = {
    12, 13, 14, 20, 21, 22, 27, 28, 29,
    103, 104, 105, 115, 116, 117, 134, 135, 136,
    149, 150, 151, 173, 174, 175, 189, 190, 191,
    206, 207, 208, 228, 229, 230, 231, 232, 233,
    235, 236, 237, 241, 242, 243, 245, 246, 247,
};
static const uint8_t SCAN_CH_COUNT = sizeof(SCAN_CH) / sizeof(SCAN_CH[0]);

static const uint32_t PROBE_TIMEOUT_MS = 250;

static uint8_t crc8(const uint8_t *data, size_t len) {
  uint8_t crc = 0;
  while (len--) {
    uint8_t b = *data++;
    for (uint8_t i = 0; i < 8; i++) {
      if ((crc ^ b) & 0x80)
        crc = (uint8_t) ((crc << 1) ^ 0xA9);
      else
        crc = (uint8_t) (crc << 1);
      b = (uint8_t) (b << 1);
    }
  }
  return crc;
}

static uint16_t rd_u16(const uint8_t *p) { return (uint16_t) (p[0] | ((uint16_t) p[1] << 8)); }

static uint32_t rd_u24(const uint8_t *p) {
  return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16);
}

static uint32_t rd_u32(const uint8_t *p) {
  return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

static int32_t s16sm(const uint8_t *p) {
  uint16_t v = rd_u16(p);
  return (v & 0x8000) ? -(int32_t) (v & 0x7FFF) : (int32_t) v;
}

static int32_t s24sm(const uint8_t *p) {
  uint32_t v = rd_u24(p);
  return (v & 0x800000UL) ? -(int32_t) (v & 0x7FFFFFUL) : (int32_t) v;
}

static int32_t s8sm(uint8_t v) { return (v & 0x80) ? -(int32_t) (v & 0x7F) : (int32_t) v; }

static float scale_u32(uint32_t v, uint8_t dot) {
  static const float divs[] = {1.0f, 10.0f, 100.0f, 1000.0f};
  return (float) v / divs[dot & 3];
}

static void log_hex(const char *prefix, const uint8_t *data, uint8_t len) {
  static const char HEX_CHARS[] = "0123456789ABCDEF";
  char buf[96 * 3 + 1];
  size_t pos = 0;
  for (uint8_t i = 0; i < len && pos + 4 < sizeof(buf); i++) {
    buf[pos++] = HEX_CHARS[data[i] >> 4];
    buf[pos++] = HEX_CHARS[data[i] & 0x0F];
    if (i + 1 < len)
      buf[pos++] = ':';
  }
  buf[pos] = '\0';
  ESP_LOGV(TAG, "%s%s", prefix, buf);
}

void MirtekComponent::setup() {
  this->spi_setup();
  if (!this->spi_is_ready()) {
    ESP_LOGE(TAG, "SPI bus не готов");
    this->mark_failed();
    return;
  }

  if (this->gdo0_pin_ == nullptr) {
    ESP_LOGE(TAG, "Не задан gdo0_pin");
    this->mark_failed();
    return;
  }
  this->gdo0_pin_->setup();

  this->radio_ok_ = this->radio_init_();
  if (!this->radio_ok_) {
    ESP_LOGE(TAG, "CC1101 не найден (version=0x%02X)", this->cc1101_version_);
    this->mark_failed();
    return;
  }

  ESP_LOGI(TAG, "CC1101 OK, version=0x%02X", this->cc1101_version_);

  this->load_channel_();
  if (this->scan_locked_)
    this->write_reg_(0x0A, this->scan_ch_);

  this->queue_ = xQueueCreate(1, sizeof(PollResult));
  if (this->queue_ == nullptr) {
    ESP_LOGE(TAG, "Не удалось создать очередь результатов");
    this->mark_failed();
    return;
  }

  BaseType_t ok = xTaskCreatePinnedToCore(task_trampoline_, "mirtek", 8192, this, 1, &this->task_, 1);
  if (ok != pdPASS) {
    ESP_LOGE(TAG, "Не удалось создать задачу опроса");
    this->mark_failed();
    return;
  }

  // Первый опрос запустит штатный update() ESPHome.
}

void MirtekComponent::loop() {
  if (this->queue_ == nullptr)
    return;

  PollResult result;
  if (xQueueReceive(this->queue_, &result, 0) == pdTRUE)
    this->publish_(result);
}

void MirtekComponent::update() {
  if (this->task_ != nullptr)
    this->poll_requested_ = true;
}

void MirtekComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "Mirtek:");
  ESP_LOGCONFIG(TAG, "  Адрес счётчика: %u", this->meter_address_);
  ESP_LOGCONFIG(TAG, "  Пауза между запросами: %u мс, повторов: %u", this->poll_gap_, this->retries_);
  ESP_LOGCONFIG(TAG, "  Канал: %u (%s)", this->scan_ch_, this->scan_locked_ ? "из flash" : "поиск");
  ESP_LOGCONFIG(TAG, "  CC1101 version: 0x%02X", this->cc1101_version_);
}

// ---------------------------------------------------------------------------
// SPI / CC1101
// ---------------------------------------------------------------------------

void MirtekComponent::write_reg_(uint8_t addr, uint8_t value) {
  this->enable();
  this->write_byte(addr);
  this->write_byte(value);
  this->disable();
}

uint8_t MirtekComponent::read_reg_(uint8_t addr) {
  this->enable();
  this->write_byte(addr | 0x80);
  uint8_t value = this->transfer_byte(0);
  this->disable();
  return value;
}

uint8_t MirtekComponent::read_status_(uint8_t addr) {
  this->enable();
  this->write_byte(addr | 0xC0);
  uint8_t value = this->transfer_byte(0);
  this->disable();
  return value;
}

void MirtekComponent::strobe_(uint8_t cmd) {
  this->enable();
  this->transfer_byte(cmd);
  this->disable();
}

void MirtekComponent::write_burst_(uint8_t addr, const uint8_t *buf, uint8_t len) {
  this->enable();
  this->write_byte(addr | 0x40);
  this->write_array(buf, len);
  this->disable();
}

void MirtekComponent::read_burst_(uint8_t addr, uint8_t *buf, uint8_t len) {
  this->enable();
  this->write_byte(addr | 0xC0);
  this->read_array(buf, len);
  this->disable();
}

bool MirtekComponent::radio_init_() {
  this->cc1101_version_ = this->read_status_(0x31);
  if (this->cc1101_version_ == 0x00 || this->cc1101_version_ == 0xFF)
    return false;

  this->strobe_(0x30);  // SRES
  delay(5);
  this->write_burst_(0x00, RF_SETTINGS, (uint8_t) sizeof(RF_SETTINGS));
  this->strobe_(0x33);  // SCAL
  delay(1);
  this->strobe_(0x3A);  // SFRX
  this->strobe_(0x3B);  // SFTX
  this->strobe_(0x34);  // SRX
  return true;
}

void MirtekComponent::radio_send_(const uint8_t *packet, uint8_t len) {
  this->strobe_(0x36);  // SIDLE
  this->strobe_(0x33);  // SCAL
  delay(1);
  this->strobe_(0x3B);  // SFTX
  this->strobe_(0x36);  // SIDLE
  this->write_reg_(0x3E, 0xC4);

  uint8_t legacy[96];
  legacy[0] = len;
  memcpy(legacy + 1, packet, len);
  uint8_t size = len + 1;

  this->write_reg_(0x3F, size);
  this->write_burst_(0x3F, legacy, size);

  this->strobe_(0x36);  // SIDLE
  this->strobe_(0x35);  // STX

  uint32_t start = millis();
  while (!this->gdo0_pin_->digital_read() && millis() - start < 500)
    delay(1);
  start = millis();
  while (this->gdo0_pin_->digital_read() && millis() - start < 500)
    delay(1);

  this->strobe_(0x3B);  // SFTX
  this->strobe_(0x3A);  // SFRX
  this->strobe_(0x34);  // SRX
}

bool MirtekComponent::check_receive_() {
  if (!this->gdo0_pin_->digital_read())
    return false;

  uint32_t start = millis();
  while (this->gdo0_pin_->digital_read() && millis() - start < 200)
    delay(1);
  return true;
}

uint8_t MirtekComponent::radio_receive_(uint8_t *buf) {
  uint8_t rxbytes = this->read_status_(0x3B);
  if ((rxbytes & 0x7F) == 0)
    return 0;

  uint8_t size = this->read_reg_(0x3F);
  if (size == 0 || size > 64) {
    this->strobe_(0x3A);
    this->strobe_(0x34);
    return 0;
  }

  this->read_burst_(0x3F, buf, size);
  uint8_t status[2];
  this->read_burst_(0x3F, status, 2);
  this->last_rssi_raw_ = status[0];
  this->last_lqi_ = status[1];

  this->strobe_(0x3A);
  this->strobe_(0x34);
  return size;
}

// ---------------------------------------------------------------------------
// Протокол
// ---------------------------------------------------------------------------

uint8_t MirtekComponent::build_request_(uint8_t cmd, const uint8_t *data, uint8_t data_len, uint8_t *out) {
  uint8_t raw[48];
  uint8_t n = 0;

  raw[n++] = 0x73;
  raw[n++] = 0x55;
  raw[n++] = (uint8_t) (0x20 | (data_len & 0x1F));
  raw[n++] = 0x00;
  raw[n++] = (uint8_t) (this->meter_address_ & 0xFF);
  raw[n++] = (uint8_t) (this->meter_address_ >> 8);
  raw[n++] = 0xFE;   /* адрес мастера — как у родного пульта */
  raw[n++] = 0xFF;
  raw[n++] = cmd;
  raw[n++] = 0x00;
  raw[n++] = 0x00;
  raw[n++] = 0x00;
  raw[n++] = 0x00;

  for (uint8_t i = 0; i < data_len; i++)
    raw[n++] = data != nullptr ? data[i] : 0x00;

  raw[n] = crc8(raw + 2, (size_t) (n - 2));
  n++;
  raw[n++] = 0x55;

  uint8_t m = 0;
  out[m++] = raw[0];
  out[m++] = raw[1];
  for (uint8_t i = 2; i < n - 1; i++) {
    if (raw[i] == 0x55) {
      out[m++] = 0x73;
      out[m++] = 0x11;
    } else if (raw[i] == 0x73) {
      out[m++] = 0x73;
      out[m++] = 0x22;
    } else {
      out[m++] = raw[i];
    }
  }
  out[m++] = raw[n - 1];
  return m;
}

MirtekComponent::RxResult MirtekComponent::receive_response_(uint8_t expected_cmd, Packet &out,
                                                             uint32_t timeout_ms) {
  out.len = 0;
  out.crc_ok = false;

  uint8_t raw[96];
  uint8_t raw_len = 0;
  uint8_t frag[96];

  uint32_t t0 = millis();
  bool saw_data = false;
  bool saw_crc_err = false;
  bool saw_cmd_err = false;
  bool saw_foreign = false;
  int8_t prefix = -1;

  while (millis() - t0 < timeout_ms) {
    if (!this->check_receive_()) {
      delay(2);
      continue;
    }

    int n = this->radio_receive_(frag);

    this->strobe_(0x36);
    this->strobe_(0x3A);
    this->strobe_(0x3B);
    this->strobe_(0x34);
    delay(2);

    if (n <= 0)
      continue;

    if (raw_len == 0) {
      if (n >= 2 && frag[0] == 0x73 && frag[1] == 0x55) {
        prefix = 0;
      } else if (n >= 3 && frag[1] == 0x73 && frag[2] == 0x55) {
        prefix = 1;
      } else {
        continue;
      }

      if (n <= prefix + 2)
        continue;
      if (frag[prefix + 2] & 0x20)
        continue;
    }

    int start = (prefix == 1) ? 1 : 0;
    if (n <= start)
      continue;

    if (raw_len + (n - start) > (int) sizeof(raw)) {
      raw_len = 0;
      prefix = -1;
      continue;
    }

    for (int i = start; i < n; i++)
      raw[raw_len++] = frag[i];
    saw_data = true;

    uint8_t d[96];
    uint8_t dn = 0;
    for (uint8_t i = 0; i < raw_len; i++) {
      if (raw[i] == 0x73 && (uint8_t) (i + 1) < raw_len) {
        if (raw[i + 1] == 0x11) {
          d[dn++] = 0x55;
          i++;
          continue;
        }
        if (raw[i + 1] == 0x22) {
          d[dn++] = 0x73;
          i++;
          continue;
        }
      }
      d[dn++] = raw[i];
    }

    if (dn < 3 || d[0] != 0x73 || d[1] != 0x55 || (d[2] & 0x20))
      continue;

    uint8_t total = (uint8_t) (15 + (d[2] & 0x1F));
    bool extra_byte = false;

    if (expected_cmd == 0x2B && dn >= total && d[total - 1] != 0x55 && dn >= (uint8_t) (total + 1) &&
        d[total] == 0x55) {
      total++;
      extra_byte = true;
    }

    if (dn < total || d[total - 1] != 0x55)
      continue;

    uint16_t src = (uint16_t) (d[6] | ((uint16_t) d[7] << 8));
    if (src != this->meter_address_) {
      saw_foreign = true;
      raw_len = 0;
      prefix = -1;
      continue;
    }

    memcpy(out.b, d, total);
    out.len = total;

    bool crc_checked = true;
    uint8_t calc = crc8(out.b + 2, (size_t) (total - 4));
    bool crc_ok = (calc == out.b[total - 2]);

    if (!crc_ok && expected_cmd == 0x2B && (extra_byte || total == 44)) {
      crc_checked = false;
      crc_ok = true;
    }

    if (!crc_ok) {
      saw_crc_err = true;
      raw_len = 0;
      prefix = -1;
      continue;
    }

    if (out.b[8] != expected_cmd) {
      saw_cmd_err = true;
      raw_len = 0;
      prefix = -1;
      continue;
    }

    out.crc_ok = crc_checked;
    return RX_OK;
  }

  if (saw_crc_err)
    return RX_BAD_CRC;
  if (saw_cmd_err)
    return RX_BAD_CMD;
  if (saw_foreign)
    return RX_FOREIGN;
  if (saw_data)
    return RX_INCOMPLETE;
  return RX_TIMEOUT;
}

MirtekComponent::RxResult MirtekComponent::query_(uint8_t cmd, const uint8_t *data, uint8_t data_len,
                                                  Packet &packet) {
  uint8_t tx[96];
  uint8_t n = this->build_request_(cmd, data, data_len, tx);

  log_hex("TX: ", tx, n);
  this->radio_send_(tx, n);
  RxResult result = this->receive_response_(cmd, packet, this->response_timeout_ms_);
  if (packet.len > 0)
    log_hex("RX: ", packet.b, packet.len);
  return result;
}

bool MirtekComponent::ask_(uint8_t cmd, const uint8_t *data, uint8_t data_len, Packet &packet) {
  for (uint8_t attempt = 0; attempt < this->retries_; attempt++) {
    RxResult result = this->query_(cmd, data, data_len, packet);
    if (result == RX_OK) {
      if (this->poll_gap_ > 0)
        delay(this->poll_gap_);
      return true;
    }

    this->last_rx_error_ = result;
    ESP_LOGW(TAG, "CMD 0x%02X: %s (попытка %u/%u)", cmd, rx_text_(result), attempt + 1, this->retries_);

    if (attempt + 1 < this->retries_)
      delay(this->poll_gap_ > 0 ? this->poll_gap_ : 200);
  }

  if (this->poll_gap_ > 0)
    delay(this->poll_gap_);
  return false;
}

void MirtekComponent::wake_meter_() {
  /* как родной пульт: частые повторы, пока счётчик не проснётся */
  for (uint8_t i = 0; i < 10; i++) {
    uint8_t tx[96];
    uint8_t n = this->build_request_(0x01, nullptr, 0, tx);
    this->radio_send_(tx, n);
    delay(200);
  }
}

bool MirtekComponent::probe_channel_() {
  uint8_t tx[96];
  uint8_t n = this->build_request_(0x01, nullptr, 0, tx);
  this->radio_send_(tx, n);
  Packet p;
  RxResult r = this->receive_response_(0x01, p, PROBE_TIMEOUT_MS);
  this->last_rx_error_ = r;
  return r == RX_OK;
}

void MirtekComponent::load_channel_() {
  this->channel_pref_ = global_preferences->make_preference<uint8_t>(fnv1_hash("mirtek_channel"), true);
  uint8_t saved = 0;
  if (!this->channel_pref_.load(&saved)) {
    ESP_LOGI(TAG, "Сохранённого канала нет — будет автопоиск");
    return;
  }
  for (uint8_t i = 0; i < SCAN_CH_COUNT; i++) {
    if (SCAN_CH[i] == saved) {
      this->scan_ch_ = saved;
      this->scan_idx_ = i;
      this->scan_locked_ = true;
      ESP_LOGI(TAG, "Загружен сохранённый канал: %u", saved);
      return;
    }
  }
  ESP_LOGW(TAG, "Сохранённый канал %u не из сетки — игнорирую", saved);
}

void MirtekComponent::save_channel_() {
  if (this->channel_pref_.save(&this->scan_ch_)) {
    ESP_LOGI(TAG, "Канал %u сохранён во flash", this->scan_ch_);
  } else {
    ESP_LOGW(TAG, "Не удалось сохранить канал %u", this->scan_ch_);
  }
}

bool MirtekComponent::do_poll_(PollResult &result) {
  result = PollResult{};
  result.channel = this->scan_ch_;
  uint32_t start = millis();
  uint8_t ok_count = 0;

  this->wake_meter_();

  Packet p;
  if (this->ask_(0x1C, nullptr, 0, p)) {
    this->parse_datetime_(p, result);
    ok_count++;
  }

  uint8_t sub = 0x00;
  if (this->ask_(0x05, &sub, 1, p)) {
    this->parse_readings_(p, result);
    ok_count++;
  }

  sub = 0x00;
  if (this->ask_(0x2B, &sub, 1, p)) {
    this->parse_instant_(p, result);
    ok_count++;
  }

  if (result.three_phase) {
    sub = 0x10;
    if (this->ask_(0x2B, &sub, 1, p)) {
      this->parse_phases_(p, result);
      ok_count++;
    }
  }

  if (this->ask_(0x10, nullptr, 0, p)) {
    this->parse_config_(p, result);
    ok_count++;
  }

  if (this->ask_(0x30, nullptr, 0, p)) {
    this->parse_getinfo_(p, result);
    ok_count++;
  }

  result.online = ok_count > 0;
  result.last_error = ok_count > 0 ? 0 : this->last_rx_error_;
  result.duration_ms = millis() - start;

  if (result.online) {
    int rssi = (this->last_rssi_raw_ >= 128) ? ((int) this->last_rssi_raw_ - 256) / 2 - 74
                                             : (int) this->last_rssi_raw_ / 2 - 74;
    result.rssi = rssi;
    result.lqi = this->last_lqi_;
  }

  ESP_LOGI(TAG, "Опрос: time=%d energy=%d instant=%d phases=%d config=%d info=%d, RSSI=%d, %lu мс",
           result.have_time, result.have_energy, result.have_instant, result.have_phases,
           result.have_config, result.have_info, result.rssi, (unsigned long) result.duration_ms);
  return result.online;
}

// ---------------------------------------------------------------------------
// Разбор ответов
// ---------------------------------------------------------------------------

void MirtekComponent::parse_datetime_(const Packet &packet, PollResult &result) {
  if (packet.len < 22)
    return;

  const uint8_t *d = packet.b + 13;
  result.role = packet.b[9];
  result.three_phase = role_is_three_phase_(result.role);
  result.sec = d[0];
  result.minute = d[1];
  result.hour = d[2];
  result.weekday = d[3];
  result.day = d[4];
  result.month = d[5];
  result.year = d[6];
  result.have_time = true;
}

void MirtekComponent::parse_readings_(const Packet &packet, PollResult &result) {
  uint8_t dl = (packet.len >= 15) ? (uint8_t) (packet.b[2] & 0x1F) : 0;
  const uint8_t *d = packet.b + 13;

  if (dl == 30) {
    result.cfg = d[1];
    result.dot = (uint8_t) (d[1] & 0x03);
    result.tariff_count = (uint8_t) (((d[1] >> 6) & 0x03) + 1);
    result.sum_raw = rd_u32(d + 6);
    result.t1_raw = rd_u32(d + 14);
    result.t2_raw = rd_u32(d + 18);
    result.have_energy = true;
    return;
  }

  if (dl == 26) {
    result.cfg = d[4];
    result.dot = (uint8_t) (d[4] & 0x03);
    result.tariff_count = (uint8_t) (((d[4] >> 6) & 0x03) + 1);
    result.sum_raw = rd_u32(d + 0);
    result.t1_raw = rd_u32(d + 10);
    result.t2_raw = rd_u32(d + 14);
    result.have_energy = true;
  }
}

void MirtekComponent::parse_instant_(const Packet &packet, PollResult &result) {
  uint8_t dl = (packet.len >= 15) ? (uint8_t) (packet.b[2] & 0x1F) : 0;
  const uint8_t *d = packet.b + 13;

  if (dl == 30) {
    result.p_raw = (int32_t) rd_u24(d + 5);
    result.q_raw = s24sm(d + 8);
    result.freq_raw = (int32_t) rd_u16(d + 11);
    result.cos_raw = s16sm(d + 13);
    result.v_raw[0] = (int32_t) rd_u16(d + 15);
    result.v_raw[1] = (int32_t) rd_u16(d + 17);
    result.v_raw[2] = (int32_t) rd_u16(d + 19);
    result.i_raw[0] = (int32_t) rd_u24(d + 21);
    result.i_raw[1] = (int32_t) rd_u24(d + 24);
    result.i_raw[2] = (int32_t) rd_u24(d + 27);
    result.have_instant = true;
    return;
  }

  if (dl == 29 || dl == 28 || dl == 25) {
    result.p_raw = (int32_t) rd_u16(d + 5);
    result.q_raw = s16sm(d + 7);
    result.freq_raw = (int32_t) rd_u16(d + 9);
    result.cos_raw = s16sm(d + 11);
    result.v_raw[0] = (int32_t) rd_u16(d + 13);
    result.v_raw[1] = (int32_t) rd_u16(d + 15);
    result.v_raw[2] = (int32_t) rd_u16(d + 17);

    if (dl == 25) {
      result.i_raw[0] = (int32_t) rd_u16(d + 19);
      result.i_raw[1] = (int32_t) rd_u16(d + 21);
      result.i_raw[2] = (int32_t) rd_u16(d + 23);
    } else {
      result.i_raw[0] = (int32_t) rd_u24(d + 19);
      result.i_raw[1] = (int32_t) rd_u24(d + 22);
      result.i_raw[2] = (int32_t) rd_u24(d + 25);
    }
    result.have_instant = true;
  }
}

void MirtekComponent::parse_phases_(const Packet &packet, PollResult &result) {
  uint8_t dl = (packet.len >= 15) ? (uint8_t) (packet.b[2] & 0x1F) : 0;
  if (dl < 30)
    return;

  const uint8_t *d = packet.b + 13;
  result.ph_cos[0] = s16sm(d + 5);
  result.ph_cos[1] = s16sm(d + 7);
  result.ph_cos[2] = s16sm(d + 9);
  result.ph_p[0] = (int32_t) rd_u16(d + 11);
  result.ph_p[1] = (int32_t) rd_u16(d + 13);
  result.ph_p[2] = (int32_t) rd_u16(d + 15);
  result.ph_q[0] = s16sm(d + 17);
  result.ph_q[1] = s16sm(d + 19);
  result.ph_q[2] = s16sm(d + 21);
  result.ph_s[0] = (int32_t) rd_u16(d + 23);
  result.ph_s[1] = (int32_t) rd_u16(d + 25);
  result.ph_s[2] = (int32_t) rd_u16(d + 27);
  result.temperature = s8sm(d[29]);
  result.have_phases = true;
}

void MirtekComponent::parse_config_(const Packet &packet, PollResult &result) {
  uint8_t dl = (packet.len >= 15) ? (uint8_t) (packet.b[2] & 0x1F) : 0;
  if (dl < 7)
    return;

  const uint8_t *d = packet.b + 13;

  if (dl < 19) {
    // Старое/переходное поколение: 7..9 байт, без реле и пломб.
    result.cfg = d[0];
    result.battery_full = d[4];
    result.battery_left = d[5];
    uint8_t role = (dl >= 8) ? d[7] : d[6];
    if (result.role == 0) {
      result.role = role;
      result.three_phase = role_is_three_phase_(result.role);
    }
    result.have_config = true;
    return;
  }

  result.cfg = d[0];
  result.battery_full = d[4];
  result.battery_left = d[5];
  result.relay_present = d[11];
  result.relay_type = d[12];
  result.relay_status = d[13];
  result.seal_present = d[14];
  result.seal_status = d[15];

  if (result.role == 0) {
    result.role = d[10];
    result.three_phase = role_is_three_phase_(result.role);
  }

  result.have_config = true;
}

void MirtekComponent::parse_getinfo_(const Packet &packet, PollResult &result) {
  uint8_t dl = (packet.len >= 15) ? (uint8_t) (packet.b[2] & 0x1F) : 0;
  if (dl < 27)
    return;

  const uint8_t *d = packet.b + 13;
  result.board_id = d[0];
  result.fw_major = d[1];
  result.fw_minor = d[2];
  result.fw_crc = rd_u16(d + 3);
  result.uptime = rd_u32(d + 5);
  result.sleep_time = rd_u32(d + 9);
  result.group = d[13];
  result.flags = d[14];
  result.uart[0] = d[25];
  result.uart[1] = d[26];
  if (dl >= 28)
    result.uart[2] = d[27];
  if (dl >= 29)
    result.uart[3] = d[28];
  if (dl >= 31) {
    result.battery_mv = rd_u16(d + 29);
    result.have_battery = true;
  }
  result.have_info = true;
}

// ---------------------------------------------------------------------------
// Публикация
// ---------------------------------------------------------------------------

void MirtekComponent::publish_(const PollResult &r) {
  auto pub = [](sensor::Sensor *s, float v) {
    if (s != nullptr)
      s->publish_state(v);
  };
  auto pub_nan = [](sensor::Sensor *s) {
    if (s != nullptr)
      s->publish_state(NAN);
  };

  pub(this->channel_, (float) r.channel);

  if (!r.online) {
    for (sensor::Sensor *s : {this->total_energy_, this->tariff1_, this->tariff2_, this->active_power_,
                              this->reactive_power_, this->frequency_, this->cos_phi_, this->voltage_l1_,
                              this->voltage_l2_, this->voltage_l3_, this->current_l1_, this->current_l2_,
                              this->current_l3_, this->phase_power_l1_, this->phase_power_l2_,
                              this->phase_power_l3_, this->phase_reactive_power_l1_,
                              this->phase_reactive_power_l2_, this->phase_reactive_power_l3_,
                              this->phase_cos_l1_, this->phase_cos_l2_, this->phase_cos_l3_,
                              this->meter_temperature_, this->rssi_, this->lqi_, this->board_id_,
                              this->group_, this->uptime_, this->sleep_time_, this->battery_voltage_}) {
      pub_nan(s);
    }
    if (this->meter_online_)
      this->meter_online_->publish_state(false);
    if (this->is_100a_)
      this->is_100a_->publish_state(false);
    if (this->last_error_)
      this->last_error_->publish_state(rx_text_(r.last_error));
    ESP_LOGW(TAG, "Счётчик недоступен: %s", rx_text_(r.last_error));
    return;
  }

  if (r.have_energy) {
    pub(this->total_energy_, scale_u32(r.sum_raw, r.dot));
    pub(this->tariff1_, scale_u32(r.t1_raw, r.dot));
    pub(this->tariff2_, scale_u32(r.t2_raw, r.dot));
  }

  if (r.have_instant) {
    pub(this->active_power_, (float) r.p_raw);
    pub(this->reactive_power_, (float) r.q_raw);
    pub(this->frequency_, (float) r.freq_raw / 100.0f);
    pub(this->cos_phi_, (float) r.cos_raw / 1000.0f);
    pub(this->voltage_l1_, (float) r.v_raw[0] / 100.0f);
    pub(this->voltage_l2_, (float) r.v_raw[1] / 100.0f);
    pub(this->voltage_l3_, (float) r.v_raw[2] / 100.0f);
    pub(this->current_l1_, (float) r.i_raw[0] / 1000.0f);
    pub(this->current_l2_, (float) r.i_raw[1] / 1000.0f);
    pub(this->current_l3_, (float) r.i_raw[2] / 1000.0f);
  }

  if (r.have_phases) {
    pub(this->phase_power_l1_, (float) r.ph_p[0]);
    pub(this->phase_power_l2_, (float) r.ph_p[1]);
    pub(this->phase_power_l3_, (float) r.ph_p[2]);
    pub(this->phase_reactive_power_l1_, (float) r.ph_q[0]);
    pub(this->phase_reactive_power_l2_, (float) r.ph_q[1]);
    pub(this->phase_reactive_power_l3_, (float) r.ph_q[2]);
    pub(this->phase_cos_l1_, (float) r.ph_cos[0] / 1000.0f);
    pub(this->phase_cos_l2_, (float) r.ph_cos[1] / 1000.0f);
    pub(this->phase_cos_l3_, (float) r.ph_cos[2] / 1000.0f);
    pub(this->meter_temperature_, (float) r.temperature);
  }

  pub(this->rssi_, (float) r.rssi);
  pub(this->lqi_, (float) r.lqi);

  if (r.have_info) {
    pub(this->board_id_, (float) r.board_id);
    pub(this->group_, (float) r.group);
    pub(this->uptime_, (float) r.uptime);
    pub(this->sleep_time_, (float) r.sleep_time);
    if (r.have_battery)
      pub(this->battery_voltage_, (float) r.battery_mv / 1000.0f);

    if (this->firmware_version_ != nullptr) {
      char buf[16];
      snprintf(buf, sizeof(buf), "%u.%u", r.fw_major, r.fw_minor);
      this->firmware_version_->publish_state(buf);
    }
    if (this->firmware_crc_ != nullptr) {
      char buf[16];
      snprintf(buf, sizeof(buf), "0x%04X", r.fw_crc);
      this->firmware_crc_->publish_state(buf);
    }
    if (this->uart_modules_ != nullptr) {
      char buf[32];
      snprintf(buf, sizeof(buf), "%u/%u/%u/%u", r.uart[0], r.uart[1], r.uart[2], r.uart[3]);
      this->uart_modules_->publish_state(buf);
    }
    if (this->is_100a_ != nullptr)
      this->is_100a_->publish_state((r.flags & 0x80) != 0);
  }

  if (r.have_time && this->meter_time_ != nullptr) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%02u.%02u.%04u %02u:%02u:%02u", (unsigned) r.day, (unsigned) r.month,
             (unsigned) (2000 + r.year), (unsigned) r.hour, (unsigned) r.minute, (unsigned) r.sec);
    this->meter_time_->publish_state(buf);
  }

  if (this->meter_role_ != nullptr && (r.have_time || r.have_config)) {
    char buf[80];
    snprintf(buf, sizeof(buf), "0x%02X %s", r.role, role_name_(r.role));
    this->meter_role_->publish_state(buf);
  }

  if (this->last_error_)
    this->last_error_->publish_state("OK");

  if (r.have_config) {
    if (this->relay_state_ != nullptr) {
      const char *state = (r.relay_present & 0x01) ? ((r.relay_status & 0x01) ? "разомкнуто" : "замкнуто")
                                                   : "нет реле";
      this->relay_state_->publish_state(state);
    }
    if (this->seal_state_)
      this->seal_state_->publish_state(seal_text_(r.seal_status));
  }

  if (this->meter_online_)
    this->meter_online_->publish_state(true);
}

// ---------------------------------------------------------------------------
// Задача
// ---------------------------------------------------------------------------

void MirtekComponent::task_trampoline_(void *arg) {
  static_cast<MirtekComponent *>(arg)->task_loop_();
}


void MirtekComponent::task_loop_() {
  while (true) {
    if (this->poll_requested_.exchange(false)) {
      PollResult result;
      result.channel = this->scan_ch_;

      if (!this->scan_locked_) {
        /* быстрый проход по сетке: короткий пинг 0x01 вместо полного опроса */
        this->write_reg_(0x0A, this->scan_ch_);
        if (this->probe_channel_()) {
          this->scan_locked_ = true;
          ESP_LOGI(TAG, "канал найден: %u", this->scan_ch_);
          this->save_channel_();
        } else {
          result.channel = this->scan_ch_;
          result.last_error = this->last_rx_error_;
          ESP_LOGD(TAG, "канал %u: нет ответа", this->scan_ch_);
          this->scan_idx_ = (uint8_t) ((this->scan_idx_ + 1) % SCAN_CH_COUNT);
          this->scan_ch_ = SCAN_CH[this->scan_idx_];
          if (this->queue_ != nullptr)
            xQueueOverwrite(this->queue_, &result);
          this->poll_requested_ = true;
        }
      }

      if (this->scan_locked_) {
        this->write_reg_(0x0A, this->scan_ch_);
        this->do_poll_(result);
        result.channel = this->scan_ch_;
        if (!result.online) {
          ESP_LOGW(TAG, "Нет ответа на канале %u — запускаю поиск", this->scan_ch_);
          this->scan_locked_ = false;
        }
        if (this->queue_ != nullptr)
          xQueueOverwrite(this->queue_, &result);
        if (!this->scan_locked_)
          this->poll_requested_ = true;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

// ---------------------------------------------------------------------------
// Справочники
// ---------------------------------------------------------------------------

const char *MirtekComponent::rx_text_(uint8_t result) {
  switch (result) {
    case RX_OK:
      return "OK";
    case RX_TIMEOUT:
      return "нет ответа";
    case RX_INCOMPLETE:
      return "неполный ответ";
    case RX_BAD_CRC:
      return "ошибка CRC";
    case RX_BAD_CMD:
      return "ответ на другую команду";
    case RX_FOREIGN:
      return "ответ от другого устройства";
    default:
      return "?";
  }
}

bool MirtekComponent::role_is_three_phase_(uint8_t role) {
  switch (role) {
    case 0x10:
    case 0x11:
    case 0x30:
    case 0x31:
    case 0x38:
    case 0x39:
    case 0x50:
    case 0x51:
    case 0x58:
    case 0x59:
    case 0x70:
    case 0x71:
    case 0x78:
    case 0x79:
    case 0x90:
    case 0x91:
    case 0x98:
    case 0x99:
    case 0xB0:
    case 0xB1:
      return false;
    default:
      return true;
  }
}

const char *MirtekComponent::role_name_(uint8_t role) {
  switch (role) {
    case 0x00:
      return "внешний модуль активной энергии";
    case 0x01:
      return "внешний модуль реактивной энергии";
    case 0x02:
      return "внешний модуль импульсов";
    case 0x10:
      return "1ф 2-элементный активный однонаправленный";
    case 0x20:
      return "3ф активный однонаправленный";
    case 0x28:
      return "3ф трансформаторный активный однонаправленный";
    case 0x30:
      return "1ф 1-элементный активный однонаправленный";
    case 0x38:
      return "1ф 2-элементный активный двунаправленный";
    case 0x40:
      return "3ф активный двунаправленный";
    case 0x48:
      return "3ф трансформаторный активный двунаправленный";
    case 0x50:
      return "1ф 1-элементный активный двунаправленный";
    case 0x58:
      return "1ф 2-элементный активный однонаправленный с параметрами сети";
    case 0x60:
      return "3ф активный однонаправленный с параметрами сети";
    case 0x68:
      return "3ф трансформаторный активный однонаправленный с параметрами сети";
    case 0x70:
      return "1ф 1-элементный активный однонаправленный с параметрами сети";
    case 0x78:
      return "1ф 2-элементный активный двунаправленный с параметрами сети";
    case 0x80:
      return "3ф активный двунаправленный с параметрами сети";
    case 0x88:
      return "3ф трансформаторный активный двунаправленный с параметрами сети";
    case 0x90:
      return "1ф 1-элементный активно-реактивный";
    case 0x98:
      return "1ф 2-элементный активно-реактивный";
    case 0xA0:
      return "3ф активно-реактивный";
    case 0xA8:
      return "3ф трансформаторный активно-реактивный";
    case 0xB0:
      return "1ф 1-элементный активный двунаправленный с параметрами сети";
    default:
      return "неизвестная роль";
  }
}

const char *MirtekComponent::seal_text_(uint8_t status) {
  switch (status) {
    case 0:
      return "OK";
    case 1:
      return "вскрыта пломба клеммника";
    case 2:
      return "вскрыта пломба корпуса";
    case 3:
      return "вскрыты пломбы клеммника и корпуса";
    default:
      return "нестандартный код";
  }
}

}  // namespace mirtek
}  // namespace esphome
