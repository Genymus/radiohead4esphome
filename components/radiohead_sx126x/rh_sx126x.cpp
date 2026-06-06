#include "rh_sx126x.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include <cmath>

namespace esphome {
namespace radiohead {

static const char *const TAG_S6 = "rh_sx126x";

// ────────────────────────────────────────────────────────────────────────────
// SPI helpers
// ────────────────────────────────────────────────────────────────────────────

void RHSX126xDriver::wait_busy() {
    if (busy_pin_ == nullptr)
        return;
    uint32_t deadline = millis() + 100;
    while (busy_pin_->digital_read()) {
        if (millis() > deadline) {
            ESP_LOGW(TAG_S6, "SX126x busy timeout");
            return;
        }
        delayMicroseconds(10);
    }
}

void RHSX126xDriver::send_command(uint8_t cmd, const uint8_t *params, size_t params_len) {
    wait_busy();
    this->enable();
    this->transfer_byte(cmd);
    for (size_t i = 0; i < params_len; i++)
        this->transfer_byte(params[i]);
    this->disable();
}

void RHSX126xDriver::read_command(uint8_t cmd, uint8_t *resp, size_t resp_len) {
    wait_busy();
    this->enable();
    this->transfer_byte(cmd);
    this->transfer_byte(0x00);  // status byte
    for (size_t i = 0; i < resp_len; i++)
        resp[i] = this->transfer_byte(0x00);
    this->disable();
}

uint16_t RHSX126xDriver::get_irq_status() {
    uint8_t resp[2];
    read_command(CMD_GET_IRQ_STATUS, resp, 2);
    return ((uint16_t)resp[0] << 8) | resp[1];
}

void RHSX126xDriver::clear_irq_status(uint16_t mask) {
    uint8_t p[2] = {(uint8_t)(mask >> 8), (uint8_t)(mask & 0xFF)};
    send_command(CMD_CLEAR_IRQ_STATUS, p, 2);
}

void RHSX126xDriver::set_standby() {
    uint8_t p = 0x00;  // STDBY_RC
    send_command(CMD_SET_STANDBY, &p, 1);
    delay(1);
}

// ────────────────────────────────────────────────────────────────────────────
// Init
// ────────────────────────────────────────────────────────────────────────────

bool RHSX126xDriver::init() {
    this->spi_setup();

    // Hardware reset
    if (reset_pin_ != nullptr) {
        reset_pin_->setup();
        reset_pin_->digital_write(false);
        delay(10);
        reset_pin_->digital_write(true);
        delay(10);
    }

    wait_busy();

    set_standby();

    // TCXO if configured
    if (tcxo_voltage_ > 0.0f) {
        uint8_t v = (uint8_t)(tcxo_voltage_ / 0.2f);  // 0.2V steps
        uint8_t p[4] = {(uint8_t)(v & 0x07), 0x00, 0x07, 0xD0};  // 32ms timeout
        send_command(CMD_SET_DIO3_AS_TCXO, p, 4);
        uint8_t cal = 0x7F;
        send_command(CMD_CALIBRATE, &cal, 1);
        wait_busy();
    }

    // Regulator
    uint8_t reg_mode = use_dcdc_ ? 0x01 : 0x00;
    send_command(CMD_SET_REGULATOR_MODE, &reg_mode, 1);

    // LoRa packet type
    uint8_t pkt_type = 0x01;
    send_command(CMD_SET_PACKET_TYPE, &pkt_type, 1);

    configure_modem();

    // DIO IRQ: TxDone, RxDone, CrcError
    uint8_t irq_p[8] = {0x00, 0x43, 0x00, 0x43, 0x00, 0x00, 0x00, 0x00};
    send_command(CMD_SET_DIO_IRQ_PARAMS, irq_p, 8);

    set_mode_rx();

    ESP_LOGD(TAG_S6, "SX126x ready at %.3f MHz, SF%u, BW%.1f kHz, CR4/%u",
             freq_mhz_, spreading_factor_, bandwidth_khz_, coding_rate_);
    return true;
}

void RHSX126xDriver::configure_modem() {
    // Set RF frequency
    uint32_t fq = (uint32_t)(((double)freq_mhz_ * 1e6 / 32e6) * (1 << 25));
    uint8_t fp[4] = {(uint8_t)(fq >> 24), (uint8_t)(fq >> 16),
                     (uint8_t)(fq >> 8), (uint8_t)(fq)};
    send_command(CMD_SET_RF_FREQUENCY, fp, 4);

    // TX params
    uint8_t tp[2] = {(uint8_t)tx_power_dbm_, 0x04};  // ramp = 200us
    send_command(CMD_SET_TX_PARAMS, tp, 2);

    // BW mapping (SX126x uses different encoding)
    uint8_t bw_code;
    if (bandwidth_khz_ <= 7.8f)        bw_code = 0x00;
    else if (bandwidth_khz_ <= 10.4f)  bw_code = 0x08;
    else if (bandwidth_khz_ <= 15.6f)  bw_code = 0x01;
    else if (bandwidth_khz_ <= 20.8f)  bw_code = 0x09;
    else if (bandwidth_khz_ <= 31.25f) bw_code = 0x02;
    else if (bandwidth_khz_ <= 41.7f)  bw_code = 0x0A;
    else if (bandwidth_khz_ <= 62.5f)  bw_code = 0x03;
    else if (bandwidth_khz_ <= 125.0f) bw_code = 0x04;
    else if (bandwidth_khz_ <= 250.0f) bw_code = 0x05;
    else                               bw_code = 0x06;  // 500 kHz

    uint8_t cr_code = coding_rate_ - 4;  // 4/5=1 .. 4/8=4
    // ldr for SF11/12 at BW125
    bool ldr = (spreading_factor_ >= 11 && bandwidth_khz_ <= 125.0f);
    uint8_t mp[4] = {spreading_factor_, bw_code, (uint8_t)cr_code, (uint8_t)(ldr ? 1 : 0)};
    send_command(CMD_SET_MODULATION_PARAMS, mp, 4);

    // Packet params: preamble(2B), header_type(1), payload_len, crc, invert_iq
    uint8_t pp[6] = {(uint8_t)(preamble_length_ >> 8), (uint8_t)(preamble_length_ & 0xFF),
                     0x00,  // explicit header
                     0xFF,  // max payload
                     (uint8_t)(crc_enable_ ? 0x01 : 0x00),
                     0x00};  // IQ standard
    send_command(CMD_SET_PACKET_PARAMS, pp, 6);

    // Sync word (0x1424 = public LoRaWAN, 0x3444 = private)
    // Map single-byte sync word to SX126x registers 0x0740..0x0741
    // SX126x exposes registers via WriteRegister (cmd 0x0D)
    uint8_t sw_p[5] = {0x07, 0x40,
                       (uint8_t)((sync_word_ & 0xF0) | 0x04),
                       (uint8_t)((sync_word_ << 4) | 0x04),
                       0x00};
    // WriteRegister command
    wait_busy();
    this->enable();
    this->transfer_byte(0x0D);
    for (auto b : sw_p) this->transfer_byte(b);
    this->disable();
}

// ────────────────────────────────────────────────────────────────────────────
// Mode control
// ────────────────────────────────────────────────────────────────────────────

bool RHSX126xDriver::set_mode_idle() {
    set_standby();
    return true;
}

bool RHSX126xDriver::set_mode_rx() {
    // Continuous RX (timeout = 0xFFFFFF)
    uint8_t p[3] = {0xFF, 0xFF, 0xFF};
    send_command(CMD_SET_RX, p, 3);
    return true;
}

bool RHSX126xDriver::set_mode_sleep() {
    uint8_t p = 0x00;
    send_command(CMD_SET_SLEEP, &p, 1);
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Loop
// ────────────────────────────────────────────────────────────────────────────

void RHSX126xDriver::loop() {
    uint16_t irq = get_irq_status();
    if (irq & IRQ_RX_DONE) {
        clear_irq_status(IRQ_RX_DONE | IRQ_CRC_ERROR);
        if (irq & IRQ_CRC_ERROR) {
            ESP_LOGW(TAG_S6, "CRC error");
        } else {
            uint8_t ps[2];
            read_command(CMD_GET_PACKET_STATUS, ps, 2);
            last_rssi_ = (int8_t)(-(ps[0] >> 1));
            last_snr_ = (int8_t)ps[1] / 4;
            rx_pending_ = true;
        }
    }
}

// ────────────────────────────────────────────────────────────────────────────
// Driver interface
// ────────────────────────────────────────────────────────────────────────────

bool RHSX126xDriver::available() {
    loop();
    return rx_pending_;
}

uint8_t RHSX126xDriver::recv_raw(uint8_t *buf, uint8_t buf_len) {
    if (!rx_pending_)
        return 0;
    rx_pending_ = false;
    uint8_t bs[2];
    read_command(CMD_GET_RX_BUFFER_STATUS, bs, 2);
    uint8_t nb = std::min(bs[0], buf_len);
    uint8_t offset = bs[1];
    // Read buffer
    wait_busy();
    this->enable();
    this->transfer_byte(CMD_READ_BUFFER);
    this->transfer_byte(offset);
    this->transfer_byte(0x00);  // status
    for (uint8_t i = 0; i < nb; i++)
        buf[i] = this->transfer_byte(0x00);
    this->disable();
    set_mode_rx();
    return nb;
}

bool RHSX126xDriver::send_raw(const uint8_t *data, uint8_t len) {
    set_standby();
    // Write buffer
    wait_busy();
    this->enable();
    this->transfer_byte(CMD_WRITE_BUFFER);
    this->transfer_byte(0x00);  // offset
    for (uint8_t i = 0; i < len; i++)
        this->transfer_byte(data[i]);
    this->disable();

    // Update payload length in packet params
    uint8_t pp[6] = {(uint8_t)(preamble_length_ >> 8), (uint8_t)(preamble_length_ & 0xFF),
                     0x00, len,
                     (uint8_t)(crc_enable_ ? 0x01 : 0x00), 0x00};
    send_command(CMD_SET_PACKET_PARAMS, pp, 6);

    clear_irq_status(0xFFFF);
    uint8_t tp[3] = {0x00, 0x00, 0x00};  // no timeout
    send_command(CMD_SET_TX, tp, 3);

    uint32_t deadline = millis() + 5000;
    while (!(get_irq_status() & IRQ_TX_DONE)) {
        if (millis() > deadline) {
            ESP_LOGW(TAG_S6, "TX timeout");
            set_mode_rx();
            return false;
        }
        yield();
    }
    clear_irq_status(IRQ_TX_DONE);
    set_mode_rx();
    return true;
}

void RHSX126xDriver::dump_config() {
    ESP_LOGCONFIG(TAG_S6, "  Transport   : SX126x LoRa");
    ESP_LOGCONFIG(TAG_S6, "  Frequency   : %.3f MHz", freq_mhz_);
    ESP_LOGCONFIG(TAG_S6, "  TX power    : %d dBm", tx_power_dbm_);
    ESP_LOGCONFIG(TAG_S6, "  SF / BW / CR: %u / %.1f kHz / 4:%u",
                  spreading_factor_, bandwidth_khz_, coding_rate_);
    ESP_LOGCONFIG(TAG_S6, "  Sync word   : 0x%02X", sync_word_);
    ESP_LOGCONFIG(TAG_S6, "  TCXO voltage: %.1f V", tcxo_voltage_);
    ESP_LOGCONFIG(TAG_S6, "  DCDC        : %s", use_dcdc_ ? "yes" : "no");
}

}  // namespace radiohead
}  // namespace esphome
