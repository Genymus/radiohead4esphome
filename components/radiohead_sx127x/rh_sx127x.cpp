#include "rh_sx127x.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"

namespace esphome {
namespace radiohead {

static const char *const TAG_SX = "rh_sx127x";

// ────────────────────────────────────────────────────────────────────────────
// SPI helpers
// ────────────────────────────────────────────────────────────────────────────

uint8_t RHSX127xDriver::read_register(uint8_t reg) {
    this->enable();
    this->transfer_byte(reg & 0x7F);  // MSB=0 → read
    uint8_t val = this->transfer_byte(0x00);
    this->disable();
    return val;
}

void RHSX127xDriver::write_register(uint8_t reg, uint8_t value) {
    this->enable();
    this->transfer_byte(reg | 0x80);  // MSB=1 → write
    this->transfer_byte(value);
    this->disable();
}

void RHSX127xDriver::read_fifo(uint8_t *buf, uint8_t len) {
    this->enable();
    this->transfer_byte(REG_FIFO & 0x7F);
    for (uint8_t i = 0; i < len; i++)
        buf[i] = this->transfer_byte(0x00);
    this->disable();
}

void RHSX127xDriver::write_fifo(const uint8_t *buf, uint8_t len) {
    this->enable();
    this->transfer_byte(REG_FIFO | 0x80);
    for (uint8_t i = 0; i < len; i++)
        this->transfer_byte(buf[i]);
    this->disable();
}

// ────────────────────────────────────────────────────────────────────────────
// Init
// ────────────────────────────────────────────────────────────────────────────

bool RHSX127xDriver::init() {
    this->spi_setup();

    // Hardware reset
    if (reset_pin_ != nullptr) {
        reset_pin_->setup();
        reset_pin_->digital_write(false);
        delay(10);
        reset_pin_->digital_write(true);
        delay(10);
    }

    // Check version register
    uint8_t version = read_register(REG_VERSION);
    if (version != 0x12) {
        ESP_LOGE(TAG_SX, "SX127x not found (version=0x%02X expected 0x12)", version);
        return false;
    }

    // Enter sleep mode to allow LoRa mode change
    write_register(REG_OP_MODE, MODE_SLEEP);
    delay(10);

    // Switch to LoRa mode
    write_register(REG_OP_MODE, MODE_LONG_RANGE | MODE_SLEEP);
    delay(10);

    // FIFO base addresses
    write_register(REG_FIFO_TX_BASE, 0x00);
    write_register(REG_FIFO_RX_BASE, 0x00);

    // LNA max gain, no boost
    write_register(REG_LNA, 0x23);

    set_frequency_internal();
    set_tx_power_internal();
    set_modem_config();

    // IRQ: DIO0 = RxDone
    write_register(REG_DIO_MAPPING1, 0x00);

    // Go to continuous RX
    set_mode_rx();

    ESP_LOGD(TAG_SX, "SX127x ready at %.3f MHz, SF%u, BW%.1f kHz, CR4/%u",
             freq_mhz_, spreading_factor_, bandwidth_khz_, coding_rate_);
    return true;
}

void RHSX127xDriver::set_frequency_internal() {
    uint64_t frf = ((uint64_t)freq_mhz_ * 1000000ULL * (1 << 19)) / 32000000ULL;
    write_register(REG_FR_MSB, (uint8_t)(frf >> 16));
    write_register(REG_FR_MID, (uint8_t)(frf >> 8));
    write_register(REG_FR_LSB, (uint8_t)(frf));
}

void RHSX127xDriver::set_tx_power_internal() {
    if (tx_power_dbm_ > 17) {
        // Use PA_BOOST + high-power mode
        write_register(REG_PA_CONFIG, 0x80 | ((tx_power_dbm_ - 2) & 0x0F));
        write_register(REG_PA_DAC, 0x87);
    } else {
        int8_t p = std::max((int8_t)2, tx_power_dbm_);
        write_register(REG_PA_CONFIG, 0x80 | ((p - 2) & 0x0F));
        write_register(REG_PA_DAC, 0x84);
    }
}

void RHSX127xDriver::set_modem_config() {
    // BW mapping
    uint8_t bw_bits;
    if (bandwidth_khz_ <= 7.8f)       bw_bits = 0;
    else if (bandwidth_khz_ <= 10.4f) bw_bits = 1;
    else if (bandwidth_khz_ <= 15.6f) bw_bits = 2;
    else if (bandwidth_khz_ <= 20.8f) bw_bits = 3;
    else if (bandwidth_khz_ <= 31.25f) bw_bits = 4;
    else if (bandwidth_khz_ <= 41.7f) bw_bits = 5;
    else if (bandwidth_khz_ <= 62.5f) bw_bits = 6;
    else if (bandwidth_khz_ <= 125.0f) bw_bits = 7;
    else if (bandwidth_khz_ <= 250.0f) bw_bits = 8;
    else                               bw_bits = 9;  // 500 kHz

    uint8_t cr_bits = (coding_rate_ - 4) & 0x07;  // CR 4/5..4/8 → 1..4
    bool implicit = false;

    uint8_t mc1 = (bw_bits << 4) | (cr_bits << 1) | (implicit ? 1 : 0);
    write_register(REG_MODEM_CONFIG1, mc1);

    uint8_t mc2 = ((spreading_factor_ & 0x0F) << 4) | (crc_enable_ ? 0x04 : 0x00);
    write_register(REG_MODEM_CONFIG2, mc2);

    // Low data rate optimization for SF11/12 at BW125
    bool ldr = (spreading_factor_ >= 11 && bandwidth_khz_ <= 125.0f);
    write_register(REG_MODEM_CONFIG3, ldr ? 0x08 : 0x00);

    write_register(REG_PREAMBLE_MSB, (uint8_t)(preamble_length_ >> 8));
    write_register(REG_PREAMBLE_LSB, (uint8_t)(preamble_length_ & 0xFF));

    write_register(REG_SYNC_WORD, sync_word_);
}

// ────────────────────────────────────────────────────────────────────────────
// Mode control
// ────────────────────────────────────────────────────────────────────────────

bool RHSX127xDriver::set_mode_idle() {
    write_register(REG_OP_MODE, MODE_LONG_RANGE | MODE_STDBY);
    return true;
}

bool RHSX127xDriver::set_mode_rx() {
    write_register(REG_FIFO_ADDR_PTR, 0x00);
    write_register(REG_IRQ_FLAGS, 0xFF);  // clear all IRQ
    write_register(REG_OP_MODE, MODE_LONG_RANGE | MODE_RX_CONTINUOUS);
    return true;
}

bool RHSX127xDriver::set_mode_sleep() {
    write_register(REG_OP_MODE, MODE_LONG_RANGE | MODE_SLEEP);
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Loop – poll IRQ register
// ────────────────────────────────────────────────────────────────────────────

void RHSX127xDriver::loop() {
    uint8_t irq = read_register(REG_IRQ_FLAGS);
    if (irq & IRQ_RX_DONE) {
        write_register(REG_IRQ_FLAGS, IRQ_RX_DONE);
        if (irq & IRQ_PAYLOAD_CRC_ERROR) {
            write_register(REG_IRQ_FLAGS, IRQ_PAYLOAD_CRC_ERROR);
            ESP_LOGW(TAG_SX, "CRC error");
        } else {
            // Capture SNR and RSSI
            int8_t snr_raw = (int8_t)read_register(REG_PKT_SNR);
            last_snr_ = snr_raw / 4;
            uint8_t rssi_raw = read_register(REG_PKT_RSSI);
            last_rssi_ = -157 + rssi_raw;  // SX1276 HF port
            rx_pending_ = true;
        }
        // Reset FIFO to RX base
        write_register(REG_FIFO_ADDR_PTR, read_register(REG_FIFO_RX_CURRENT));
    }
}

// ────────────────────────────────────────────────────────────────────────────
// Driver interface
// ────────────────────────────────────────────────────────────────────────────

bool RHSX127xDriver::available() {
    loop();
    return rx_pending_;
}

uint8_t RHSX127xDriver::recv_raw(uint8_t *buf, uint8_t buf_len) {
    if (!rx_pending_)
        return 0;
    rx_pending_ = false;
    uint8_t nb = read_register(REG_RX_NB_BYTES);
    if (nb > buf_len)
        nb = buf_len;
    write_register(REG_FIFO_ADDR_PTR, read_register(REG_FIFO_RX_CURRENT));
    read_fifo(buf, nb);
    set_mode_rx();
    return nb;
}

bool RHSX127xDriver::send_raw(const uint8_t *data, uint8_t len) {
    set_mode_idle();

    write_register(REG_FIFO_ADDR_PTR, 0x00);
    write_fifo(data, len);
    write_register(REG_PAYLOAD_LENGTH, len);

    // Clear IRQ and switch to TX
    write_register(REG_IRQ_FLAGS, 0xFF);
    write_register(REG_OP_MODE, MODE_LONG_RANGE | MODE_TX);

    // Wait for TX done (blocking, with timeout)
    uint32_t deadline = millis() + 5000;
    while (!(read_register(REG_IRQ_FLAGS) & IRQ_TX_DONE)) {
        if (millis() > deadline) {
            ESP_LOGW(TAG_SX, "TX timeout");
            set_mode_rx();
            return false;
        }
        yield();
    }
    write_register(REG_IRQ_FLAGS, IRQ_TX_DONE);
    set_mode_rx();
    return true;
}

void RHSX127xDriver::dump_config() {
    ESP_LOGCONFIG(TAG_SX, "  Transport   : SX127x LoRa");
    ESP_LOGCONFIG(TAG_SX, "  Frequency   : %.3f MHz", freq_mhz_);
    ESP_LOGCONFIG(TAG_SX, "  TX power    : %d dBm", tx_power_dbm_);
    ESP_LOGCONFIG(TAG_SX, "  SF / BW / CR: %u / %.1f kHz / 4:%u",
                  spreading_factor_, bandwidth_khz_, coding_rate_);
    ESP_LOGCONFIG(TAG_SX, "  Sync word   : 0x%02X", sync_word_);
    ESP_LOGCONFIG(TAG_SX, "  CRC         : %s", crc_enable_ ? "on" : "off");
}

}  // namespace radiohead
}  // namespace esphome
