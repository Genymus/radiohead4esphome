#include "rh_nrf24l01.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"

namespace esphome {
namespace radiohead {

static const char *const TAG_NRF = "rh_nrf24l01";

// ────────────────────────────────────────────────────────────────────────────
// SPI helpers
// ────────────────────────────────────────────────────────────────────────────

uint8_t RHnRF24L01Driver::read_reg(uint8_t reg) {
    this->enable();
    this->transfer_byte(NRF_CMD_R_REGISTER | (reg & 0x1F));
    uint8_t val = this->transfer_byte(NRF_CMD_NOP);
    this->disable();
    return val;
}

void RHnRF24L01Driver::write_reg(uint8_t reg, uint8_t val) {
    this->enable();
    this->transfer_byte(NRF_CMD_W_REGISTER | (reg & 0x1F));
    this->transfer_byte(val);
    this->disable();
}

void RHnRF24L01Driver::write_reg_multi(uint8_t reg, const uint8_t *data, uint8_t len) {
    this->enable();
    this->transfer_byte(NRF_CMD_W_REGISTER | (reg & 0x1F));
    for (uint8_t i = 0; i < len; i++)
        this->transfer_byte(data[i]);
    this->disable();
}

void RHnRF24L01Driver::read_reg_multi(uint8_t reg, uint8_t *data, uint8_t len) {
    this->enable();
    this->transfer_byte(NRF_CMD_R_REGISTER | (reg & 0x1F));
    for (uint8_t i = 0; i < len; i++)
        data[i] = this->transfer_byte(NRF_CMD_NOP);
    this->disable();
}

uint8_t RHnRF24L01Driver::get_status() {
    this->enable();
    uint8_t s = this->transfer_byte(NRF_CMD_NOP);
    this->disable();
    return s;
}

void RHnRF24L01Driver::build_address(uint8_t node, uint8_t *addr5) {
    // 5-byte address: {0xE7, 0xE7, network_id, node_address, 0xA5}
    addr5[0] = 0xE7;
    addr5[1] = 0xE7;
    addr5[2] = network_id_;
    addr5[3] = node;
    addr5[4] = 0xA5;
}

// ────────────────────────────────────────────────────────────────────────────
// Init
// ────────────────────────────────────────────────────────────────────────────

bool RHnRF24L01Driver::init() {
    this->spi_setup();
    if (ce_pin_) {
        ce_pin_->setup();
        ce_pin_->digital_write(false);
    }
    delay(5);

    // Power up (PRX mode initially)
    write_reg(NRF_CONFIG, 0x0B);  // CRC 2B, power up, PRX
    delay(5);

    // Auto-ack on all pipes
    write_reg(NRF_EN_AA, 0x3F);
    // Enable pipes 0 and 1
    write_reg(NRF_EN_RXADDR, 0x03);
    // 5-byte address width
    write_reg(NRF_SETUP_AW, 0x03);
    // Auto retransmit: 500us, 10 retries
    write_reg(NRF_SETUP_RETR, 0x24);
    // RF channel
    write_reg(NRF_RF_CH, channel_);
    // RF setup: data rate + power
    uint8_t rf_setup;
    if (data_rate_250kbps_)
        rf_setup = 0x20 | ((tx_power_ & 0x03) << 1);
    else
        rf_setup = 0x00 | ((tx_power_ & 0x03) << 1);  // 1 Mbps
    write_reg(NRF_RF_SETUP, rf_setup);

    // Broadcast address on pipe 0 (all 0xFF)
    uint8_t broadcast_addr[5] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    write_reg_multi(NRF_RX_ADDR_P0, broadcast_addr, 5);

    // Unicast address on pipe 1
    uint8_t my_addr[5];
    build_address(node_address_, my_addr);
    write_reg_multi(NRF_RX_ADDR_P1, my_addr, 5);
    write_reg_multi(NRF_TX_ADDR, broadcast_addr, 5);

    // Fixed payload width 32 bytes on pipes 0 and 1
    write_reg(NRF_RX_PW_P0, 32);
    write_reg(NRF_RX_PW_P1, 32);

    // Disable dynamic payload
    write_reg(NRF_DYNPD, 0x00);
    write_reg(NRF_FEATURE, 0x00);

    set_mode_rx();

    uint8_t ver = read_reg(NRF_RF_SETUP);
    ESP_LOGD(TAG_NRF, "nRF24L01 ready (ch=%u rf_setup=0x%02X)", channel_, ver);
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Mode control
// ────────────────────────────────────────────────────────────────────────────

bool RHnRF24L01Driver::set_mode_idle() {
    if (ce_pin_) ce_pin_->digital_write(false);
    write_reg(NRF_CONFIG, 0x0A);  // PRX, no power
    return true;
}

bool RHnRF24L01Driver::set_mode_rx() {
    if (ce_pin_) ce_pin_->digital_write(false);
    write_reg(NRF_CONFIG, 0x0B);  // PRX, powered
    if (ce_pin_) ce_pin_->digital_write(true);
    delayMicroseconds(130);  // Tstby2a
    return true;
}

bool RHnRF24L01Driver::set_mode_sleep() {
    if (ce_pin_) ce_pin_->digital_write(false);
    write_reg(NRF_CONFIG, 0x08);  // power down
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Driver interface
// ────────────────────────────────────────────────────────────────────────────

bool RHnRF24L01Driver::available() {
    uint8_t status = get_status();
    return (status >> 1) & 0x07;  // RX_P_NO != 7 means RX FIFO not empty
}

uint8_t RHnRF24L01Driver::recv_raw(uint8_t *buf, uint8_t buf_len) {
    uint8_t len = std::min(buf_len, (uint8_t)32);
    this->enable();
    this->transfer_byte(NRF_CMD_R_RX_PAYLOAD);
    for (uint8_t i = 0; i < len; i++)
        buf[i] = this->transfer_byte(NRF_CMD_NOP);
    this->disable();
    // Clear RX_DR flag
    write_reg(0x07, 0x40);
    return len;
}

bool RHnRF24L01Driver::send_raw(const uint8_t *data, uint8_t len) {
    if (len > 32) len = 32;

    if (ce_pin_) ce_pin_->digital_write(false);
    // Switch to PTX
    write_reg(NRF_CONFIG, 0x0A);  // PTX, powered
    delay(1);

    // Set TX address to broadcast
    uint8_t broadcast[5] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    write_reg_multi(NRF_TX_ADDR, broadcast, 5);
    write_reg_multi(NRF_RX_ADDR_P0, broadcast, 5);

    // Flush TX FIFO and write payload
    this->enable();
    this->transfer_byte(NRF_CMD_FLUSH_TX);
    this->disable();

    uint8_t padded[32] = {};
    memcpy(padded, data, len);
    this->enable();
    this->transfer_byte(NRF_CMD_W_TX_PAYLOAD);
    for (uint8_t i = 0; i < 32; i++)
        this->transfer_byte(padded[i]);
    this->disable();

    // Pulse CE to start TX
    if (ce_pin_) {
        ce_pin_->digital_write(true);
        delayMicroseconds(15);
        ce_pin_->digital_write(false);
    }

    // Wait for TX_DS or MAX_RT
    uint32_t deadline = millis() + 200;
    uint8_t status;
    do {
        status = get_status();
        if (millis() > deadline) break;
    } while (!(status & 0x20) && !(status & 0x10));

    write_reg(0x07, 0x70);  // clear TX_DS, MAX_RT, RX_DR

    // Restore RX mode
    set_mode_rx();
    return (status & 0x20) != 0;  // TX_DS set = success
}

void RHnRF24L01Driver::dump_config() {
    ESP_LOGCONFIG(TAG_NRF, "  Transport : nRF24L01 (channel=%u, %s, power=%u)",
                  channel_, data_rate_250kbps_ ? "250kbps" : "1Mbps", tx_power_);
}

}  // namespace radiohead
}  // namespace esphome
