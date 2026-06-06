#include "rh_cc1101.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include <cmath>

namespace esphome {
namespace radiohead {

static const char *const TAG_CC = "rh_cc1101";

// ────────────────────────────────────────────────────────────────────────────
// SPI helpers
// ────────────────────────────────────────────────────────────────────────────

uint8_t RHCC1101Driver::read_reg(uint8_t reg) {
    this->enable();
    this->transfer_byte(reg | 0x80);  // read single
    uint8_t val = this->transfer_byte(0x00);
    this->disable();
    return val;
}

void RHCC1101Driver::write_reg(uint8_t reg, uint8_t val) {
    this->enable();
    this->transfer_byte(reg & 0x3F);  // write single
    this->transfer_byte(val);
    this->disable();
}

void RHCC1101Driver::strobe(uint8_t cmd) {
    this->enable();
    this->transfer_byte(cmd);
    this->disable();
}

uint8_t RHCC1101Driver::read_status(uint8_t reg) {
    this->enable();
    this->transfer_byte(reg | 0xC0);  // read burst
    uint8_t val = this->transfer_byte(0x00);
    this->disable();
    return val;
}

// ────────────────────────────────────────────────────────────────────────────
// Frequency calculation (26 MHz crystal)
// ────────────────────────────────────────────────────────────────────────────

void RHCC1101Driver::set_frequency_internal() {
    uint32_t freq = (uint32_t)((freq_mhz_ * 1e6 / 26e6) * 65536.0f);
    write_reg(CC_FREQ2, (freq >> 16) & 0xFF);
    write_reg(CC_FREQ1, (freq >> 8) & 0xFF);
    write_reg(CC_FREQ0, freq & 0xFF);
}

// ────────────────────────────────────────────────────────────────────────────
// Bit rate & RX bandwidth calculation
// ────────────────────────────────────────────────────────────────────────────

void RHCC1101Driver::set_bit_rate_internal() {
    // DR = f_xosc / (256 + DRATE_M) * 2^DRATE_E
    float dr = (float)bit_rate_;
    float xosc = 26e6f;
    uint8_t drate_e = (uint8_t)(std::log2(dr * 256.0f / xosc));
    uint8_t drate_m = (uint8_t)((dr * (1UL << (28 - drate_e))) / xosc - 256 + 0.5f);
    // BW: CHANBW = f_xosc / (8 * (4 + CHANBW_M) * 2^CHANBW_E)
    // Approximate: pick closest from table
    uint8_t bw_e = 0, bw_m = 0;
    float bw_target = rx_bw_khz_ * 1e3f;
    float best_diff = 1e9f;
    for (uint8_t e = 0; e < 4; e++) {
        for (uint8_t m = 0; m < 4; m++) {
            float bw = xosc / (8.0f * (4 + m) * (1 << e));
            float diff = fabsf(bw - bw_target);
            if (diff < best_diff) {
                best_diff = diff;
                bw_e = e;
                bw_m = m;
            }
        }
    }
    write_reg(CC_MDMCFG4, ((bw_e & 0x03) << 6) | ((bw_m & 0x03) << 4) | (drate_e & 0x0F));
    write_reg(CC_MDMCFG3, drate_m);

    // Deviation (FSK only)
    float dev = deviation_khz_ * 1e3f;
    uint8_t dev_e = (uint8_t)(std::log2(dev * 8.0f / xosc));
    uint8_t dev_m = (uint8_t)((dev * (1UL << (20 - dev_e))) / xosc - 8 + 0.5f);
    write_reg(CC_DEVIATN, ((dev_e & 0x07) << 4) | (dev_m & 0x07));
}

// ────────────────────────────────────────────────────────────────────────────
// Init
// ────────────────────────────────────────────────────────────────────────────

bool RHCC1101Driver::init() {
    this->spi_setup();
    delay(10);

    strobe(CC_SRES);  // Software reset
    delay(10);

    // Verify version register
    uint8_t ver = read_status(CC_VERSION);
    if (ver != 0x14) {
        ESP_LOGE(TAG_CC, "CC1101 not found (version=0x%02X expected 0x14)", ver);
        return false;
    }

    strobe(CC_SIDLE);
    strobe(CC_SFRX);
    strobe(CC_SFTX);

    // GDO0: assert on RX FIFO threshold or end-of-packet
    write_reg(CC_IOCFG0, 0x07);  // assert on sync word, deassert after packet

    // FIFO threshold = 33 bytes (FIFO > 32)
    write_reg(CC_FIFOTHR, 0x47);

    // Sync word 0xD391 (custom)
    write_reg(CC_SYNC1, 0xD3);
    write_reg(CC_SYNC0, 0x91);

    // Packet control: CRC on, address check off, variable length
    write_reg(CC_PKTCTRL1, 0x04);  // append RSSI+LQI
    write_reg(CC_PKTCTRL0, 0x05);  // CRC on, variable length, whitening off

    // Max packet length 61
    write_reg(CC_PKTLEN, 0x3D);

    // Modulation: sync-word mode 3 (30/32 bits), modulation in bits[4:2]
    write_reg(CC_MDMCFG2, 0x12 | ((modulation_ & 0x07) << 4));
    // Preamble 4 bytes, no FEC, chan spacing 200 kHz
    write_reg(CC_MDMCFG1, 0x22);

    set_frequency_internal();
    set_bit_rate_internal();

    // TX power table (0 dBm as default)
    // Power levels: PA table index 0 = patable[0]
    write_reg(0x3E, 0x60);  // PATABLE[0] ≈ 0 dBm

    // AGCCTRL
    write_reg(CC_AGCCTRL2, 0x43);

    // Stay in RX after receiving a packet, go to RX after TX
    write_reg(CC_MCSM1, 0x3F);
    write_reg(CC_MCSM0, 0x18);

    strobe(CC_SCAL);
    delay(5);

    set_mode_rx();

    ESP_LOGD(TAG_CC, "CC1101 ready at %.3f MHz, %u bps, mod=%u", freq_mhz_, bit_rate_, modulation_);
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Mode control
// ────────────────────────────────────────────────────────────────────────────

bool RHCC1101Driver::set_mode_idle() {
    strobe(CC_SIDLE);
    return true;
}

bool RHCC1101Driver::set_mode_rx() {
    strobe(CC_SIDLE);
    strobe(CC_SRX);
    return true;
}

bool RHCC1101Driver::set_mode_sleep() {
    strobe(CC_SIDLE);
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Driver interface
// ────────────────────────────────────────────────────────────────────────────

bool RHCC1101Driver::available() {
    if (gdo0_pin_ != nullptr)
        return gdo0_pin_->digital_read();
    // Fall back to status byte
    uint8_t rxbytes = read_status(0xFB);  // RXBYTES
    return rxbytes > 0;
}

uint8_t RHCC1101Driver::recv_raw(uint8_t *buf, uint8_t buf_len) {
    uint8_t rxbytes = read_status(0xFB);
    if (rxbytes < 2)
        return 0;

    // First byte in RX FIFO is packet length
    this->enable();
    this->transfer_byte(CC_RXFIFO | 0xC0);  // burst read
    uint8_t pkt_len = this->transfer_byte(0x00);
    if (pkt_len > buf_len) pkt_len = buf_len;
    if (pkt_len > 61) pkt_len = 61;
    for (uint8_t i = 0; i < pkt_len; i++)
        buf[i] = this->transfer_byte(0x00);
    // Read appended status (RSSI + LQI+CRC_OK)
    uint8_t rssi_raw = this->transfer_byte(0x00);
    uint8_t lqi_crc = this->transfer_byte(0x00);
    this->disable();

    if (!(lqi_crc & 0x80)) {
        // CRC error
        strobe(CC_SFRX);
        return 0;
    }

    last_rssi_ = (int8_t)(rssi_raw >= 128 ? (rssi_raw - 256) / 2 - 74 : rssi_raw / 2 - 74);
    return pkt_len;
}

bool RHCC1101Driver::send_raw(const uint8_t *data, uint8_t len) {
    if (len > 61)
        return false;

    strobe(CC_SIDLE);
    strobe(CC_SFTX);

    // Write length + payload to TX FIFO
    this->enable();
    this->transfer_byte(0x3F | 0x40);  // burst write to TX FIFO
    this->transfer_byte(len);
    for (uint8_t i = 0; i < len; i++)
        this->transfer_byte(data[i]);
    this->disable();

    strobe(CC_STX);

    // Wait until TX done (GDO0 goes low)
    uint32_t deadline = millis() + 500;
    if (gdo0_pin_ != nullptr) {
        while (gdo0_pin_->digital_read()) {
            if (millis() > deadline) {
                ESP_LOGW(TAG_CC, "TX timeout");
                strobe(CC_SIDLE);
                set_mode_rx();
                return false;
            }
        }
    } else {
        delay(100);  // best-effort without IRQ pin
    }

    set_mode_rx();
    return true;
}

void RHCC1101Driver::dump_config() {
    static const char *const MOD_NAMES[] = {"2-FSK", "GFSK", "?", "OOK", "4-FSK", "?", "?", "MSK"};
    ESP_LOGCONFIG(TAG_CC, "  Transport   : CC1101");
    ESP_LOGCONFIG(TAG_CC, "  Frequency   : %.3f MHz", freq_mhz_);
    ESP_LOGCONFIG(TAG_CC, "  Modulation  : %s", MOD_NAMES[modulation_ & 7]);
    ESP_LOGCONFIG(TAG_CC, "  Bit rate    : %u bps", bit_rate_);
    ESP_LOGCONFIG(TAG_CC, "  RX BW       : %.1f kHz", rx_bw_khz_);
}

}  // namespace radiohead
}  // namespace esphome
