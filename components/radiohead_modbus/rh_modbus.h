#pragma once

#include "esphome/core/component.h"
#include "esphome/components/radiohead/radiohead_component.h"
#include <vector>
#include <functional>
#include <map>

namespace esphome {
namespace radiohead {

/**
 * RHModbusComponent
 *
 * Emulates Modbus RTU over RadioHead.
 *
 * Supports function codes:
 *   0x01 – Read Coils
 *   0x02 – Read Discrete Inputs
 *   0x03 – Read Holding Registers
 *   0x04 – Read Input Registers
 *   0x05 – Write Single Coil
 *   0x06 – Write Single Register
 *   0x0F – Write Multiple Coils
 *   0x10 – Write Multiple Registers
 *
 * Wire format (payload):
 *   [0]     slave_address
 *   [1]     function_code
 *   [2..N]  PDU data
 *   [N+1..N+2] CRC16 (Modbus CRC, little-endian)
 */
class RHModbusComponent : public Component {
 public:
    struct ModbusRequest {
        uint8_t slave;
        uint8_t function;
        uint16_t start_address;
        uint16_t count;
        std::vector<uint16_t> data;  // for write requests
    };

    struct ModbusResponse {
        uint8_t slave;
        uint8_t function;
        bool success;
        std::vector<uint16_t> data;
    };

    using RequestCallback = std::function<void(const ModbusRequest &req, uint8_t from)>;
    using ResponseCallback = std::function<void(const ModbusResponse &resp, uint8_t from)>;

    // ── Configuration ─────────────────────────────────────────────────────────
    void set_rh_component(RHComponent *rh) { rh_ = rh; }
    void set_slave_address(uint8_t addr) { slave_address_ = addr; }
    void set_is_master(bool master) { is_master_ = master; }
    void set_timeout_ms(uint32_t ms) { timeout_ms_ = ms; }
    void set_max_registers(uint8_t n) { max_registers_ = n; }

    // ── Component lifecycle ───────────────────────────────────────────────────
    void setup() override;
    void loop() override;
    void dump_config() override;

    // ── Master API ────────────────────────────────────────────────────────────
    bool send_request(const ModbusRequest &req, uint8_t target_node = RH_BROADCAST_ADDRESS);
    void add_response_callback(ResponseCallback cb) { response_cbs_.push_back(std::move(cb)); }

    // ── Slave API ─────────────────────────────────────────────────────────────
    void add_request_callback(RequestCallback cb) { request_cbs_.push_back(std::move(cb)); }
    bool send_response(const ModbusResponse &resp, uint8_t to);

    // Register bank (slave side) – simple word array
    void set_holding_register(uint16_t addr, uint16_t value);
    uint16_t get_holding_register(uint16_t addr) const;
    void set_coil(uint16_t addr, bool value);
    bool get_coil(uint16_t addr) const;

 protected:
    void on_receive(const RHMessage &msg);
    bool build_request(const ModbusRequest &req, uint8_t *buf, uint8_t &len);
    bool parse_pdu(const uint8_t *data, uint8_t len, uint8_t from);
    void handle_as_slave(uint8_t fc, uint16_t addr, uint16_t count,
                          const uint8_t *data, uint8_t data_len, uint8_t from);

    static uint16_t crc16(const uint8_t *buf, size_t len);

    RHComponent *rh_{nullptr};
    uint8_t slave_address_{1};
    bool is_master_{true};
    uint32_t timeout_ms_{1000};
    uint8_t max_registers_{32};

    std::vector<RequestCallback> request_cbs_;
    std::vector<ResponseCallback> response_cbs_;

    // Register bank
    std::map<uint16_t, uint16_t> holding_registers_;
    std::map<uint16_t, bool> coils_;
};

}  // namespace radiohead
}  // namespace esphome
