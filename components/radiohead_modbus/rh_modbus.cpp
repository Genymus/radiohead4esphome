#include "rh_modbus.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include <cstring>

namespace esphome {
namespace radiohead {

static const char *const TAG_MB = "rh_modbus";

// ────────────────────────────────────────────────────────────────────────────
// Modbus CRC-16
// ────────────────────────────────────────────────────────────────────────────

uint16_t RHModbusComponent::crc16(const uint8_t *buf, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 1)
                crc = (crc >> 1) ^ 0xA001;
            else
                crc >>= 1;
        }
    }
    return crc;
}

// ────────────────────────────────────────────────────────────────────────────
// Setup
// ────────────────────────────────────────────────────────────────────────────

void RHModbusComponent::setup() {
    if (rh_ == nullptr) {
        mark_failed();
        return;
    }
    rh_->add_on_receive_callback([this](const RHMessage &msg) { on_receive(msg); });
    ESP_LOGD(TAG_MB, "Modbus component ready (addr=%u, %s)", slave_address_,
             is_master_ ? "master" : "slave");
}

void RHModbusComponent::loop() {
    // Future: timeout handling for pending master requests
}

void RHModbusComponent::dump_config() {
    ESP_LOGCONFIG(TAG_MB, "Modbus (over RadioHead):");
    ESP_LOGCONFIG(TAG_MB, "  Address    : %u", slave_address_);
    ESP_LOGCONFIG(TAG_MB, "  Mode       : %s", is_master_ ? "master" : "slave");
    ESP_LOGCONFIG(TAG_MB, "  Timeout    : %u ms", timeout_ms_);
}

// ────────────────────────────────────────────────────────────────────────────
// Register bank
// ────────────────────────────────────────────────────────────────────────────

void RHModbusComponent::set_holding_register(uint16_t addr, uint16_t value) {
    holding_registers_[addr] = value;
}

uint16_t RHModbusComponent::get_holding_register(uint16_t addr) const {
    auto it = holding_registers_.find(addr);
    return it != holding_registers_.end() ? it->second : 0;
}

void RHModbusComponent::set_coil(uint16_t addr, bool value) {
    coils_[addr] = value;
}

bool RHModbusComponent::get_coil(uint16_t addr) const {
    auto it = coils_.find(addr);
    return it != coils_.end() ? it->second : false;
}

// ────────────────────────────────────────────────────────────────────────────
// Master: build and send a request
// ────────────────────────────────────────────────────────────────────────────

bool RHModbusComponent::build_request(const ModbusRequest &req, uint8_t *buf, uint8_t &len) {
    buf[0] = req.slave;
    buf[1] = req.function;
    buf[2] = (uint8_t)(req.start_address >> 8);
    buf[3] = (uint8_t)(req.start_address);
    buf[4] = (uint8_t)(req.count >> 8);
    buf[5] = (uint8_t)(req.count);
    len = 6;

    if (req.function == 0x0F || req.function == 0x10) {
        // Write multiple: also include data bytes
        buf[6] = (uint8_t)(req.data.size() * 2);
        len = 7;
        for (auto w : req.data) {
            if (len + 2 > 64) break;
            buf[len++] = (uint8_t)(w >> 8);
            buf[len++] = (uint8_t)(w);
        }
    }

    uint16_t crc = crc16(buf, len);
    buf[len++] = (uint8_t)(crc & 0xFF);
    buf[len++] = (uint8_t)(crc >> 8);
    return true;
}

bool RHModbusComponent::send_request(const ModbusRequest &req, uint8_t target_node) {
    uint8_t buf[70];
    uint8_t len;
    if (!build_request(req, buf, len))
        return false;
    return rh_->send(buf, len, target_node);
}

bool RHModbusComponent::send_response(const ModbusResponse &resp, uint8_t to) {
    uint8_t buf[130];
    buf[0] = resp.slave;
    if (!resp.success) {
        buf[1] = resp.function | 0x80;  // error response
        buf[2] = 0x03;  // illegal data value
        uint16_t crc = crc16(buf, 3);
        buf[3] = (uint8_t)(crc & 0xFF);
        buf[4] = (uint8_t)(crc >> 8);
        return rh_->send(buf, 5, to);
    }
    buf[1] = resp.function;
    buf[2] = (uint8_t)(resp.data.size() * 2);
    uint8_t len = 3;
    for (auto w : resp.data) {
        buf[len++] = (uint8_t)(w >> 8);
        buf[len++] = (uint8_t)(w);
    }
    uint16_t crc = crc16(buf, len);
    buf[len++] = (uint8_t)(crc & 0xFF);
    buf[len++] = (uint8_t)(crc >> 8);
    return rh_->send(buf, len, to);
}

// ────────────────────────────────────────────────────────────────────────────
// Receive dispatch
// ────────────────────────────────────────────────────────────────────────────

void RHModbusComponent::on_receive(const RHMessage &msg) {
    const uint8_t *data = msg.payload;
    uint8_t len = msg.payload_len;

    if (len < 4) return;

    // Verify CRC
    uint16_t got_crc = (uint16_t)data[len - 2] | ((uint16_t)data[len - 1] << 8);
    uint16_t exp_crc = crc16(data, len - 2);
    if (got_crc != exp_crc) {
        ESP_LOGW(TAG_MB, "Modbus CRC error");
        return;
    }

    uint8_t slave = data[0];
    uint8_t fc = data[1];
    bool is_response = (slave == slave_address_) && !(fc & 0x80);

    if (is_master_ && is_response) {
        // Parse response
        ModbusResponse resp;
        resp.slave = slave;
        resp.function = fc & 0x7F;
        resp.success = !(fc & 0x80);
        if (resp.success && len > 4) {
            uint8_t byte_count = data[2];
            for (int i = 0; i + 1 < byte_count && i + 3 < len - 2; i += 2)
                resp.data.push_back(((uint16_t)data[3 + i] << 8) | data[4 + i]);
        }
        for (auto &cb : response_cbs_) cb(resp, msg.from);
    } else if (!is_master_ && slave == slave_address_) {
        // We're the addressed slave
        if (len < 6) return;
        uint16_t addr = ((uint16_t)data[2] << 8) | data[3];
        uint16_t count = ((uint16_t)data[4] << 8) | data[5];
        uint8_t data_len = (len > 7) ? data[6] : 0;

        // Automatic register service
        handle_as_slave(fc, addr, count, data + 7, data_len, msg.from);

        ModbusRequest req;
        req.slave = slave;
        req.function = fc;
        req.start_address = addr;
        req.count = count;
        for (auto &cb : request_cbs_) cb(req, msg.from);
    }
}

void RHModbusComponent::handle_as_slave(uint8_t fc, uint16_t addr, uint16_t count,
                                         const uint8_t *data, uint8_t data_len,
                                         uint8_t from) {
    ModbusResponse resp;
    resp.slave = slave_address_;
    resp.function = fc;
    resp.success = true;

    switch (fc) {
        case 0x03:  // Read Holding Registers
        case 0x04:  // Read Input Registers
            for (uint16_t i = 0; i < count && i < max_registers_; i++)
                resp.data.push_back(get_holding_register(addr + i));
            break;

        case 0x01:  // Read Coils
        case 0x02:  // Read Discrete Inputs
            for (uint16_t i = 0; i < count && i < max_registers_; i++)
                resp.data.push_back(get_coil(addr + i) ? 0xFF00 : 0x0000);
            break;

        case 0x06:  // Write Single Register
            if (data_len >= 2)
                set_holding_register(addr, ((uint16_t)data[0] << 8) | data[1]);
            break;

        case 0x05:  // Write Single Coil
            if (data_len >= 2)
                set_coil(addr, ((uint16_t)data[0] << 8) | data[1] ? true : false);
            break;

        case 0x10:  // Write Multiple Registers
            for (uint8_t i = 0; i + 1 < data_len && i / 2 < count; i += 2)
                set_holding_register(addr + i/2, ((uint16_t)data[i] << 8) | data[i+1]);
            break;

        default:
            resp.success = false;
            break;
    }

    send_response(resp, from);
}

}  // namespace radiohead
}  // namespace esphome
