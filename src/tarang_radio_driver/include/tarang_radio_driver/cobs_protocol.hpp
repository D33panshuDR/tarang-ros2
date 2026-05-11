#pragma once

#include "protocol_base.hpp"
#include <vector>
#include <cstdint>

namespace tarang_radio_driver {

class CobsProtocol : public ProtocolBase {
private:
    std::vector<uint8_t> rx_buffer_;

public:
    CobsProtocol() = default;
    ~CobsProtocol() override = default;

    std::vector<uint8_t> encode(const std::vector<uint8_t>& payload) override {
        std::vector<uint8_t> result;
        if (payload.empty()) return result;

        result.push_back(0x00); // Placeholder for first offset
        uint8_t code = 1;
        size_t code_idx = 0;

        for (uint8_t byte : payload) {
            if (byte == 0) {
                result[code_idx] = code;
                code = 1;
                code_idx = result.size();
                result.push_back(0x00);
            } else {
                result.push_back(byte);
                code++;
                if (code == 0xFF) {
                    result[code_idx] = code;
                    code = 1;
                    code_idx = result.size();
                    result.push_back(0x00);
                }
            }
        }
        result[code_idx] = code;
        result.push_back(0x00); // Frame delimiter
        return result;
    }

    std::vector<std::vector<uint8_t>> decode(const std::vector<uint8_t>& data) override {
        std::vector<std::vector<uint8_t>> decoded_payloads;
        
        for (uint8_t b : data) {
            if (b == 0x00) {
                if (!rx_buffer_.empty()) {
                    auto decoded = decode_frame(rx_buffer_);
                    if (!decoded.empty()) {
                        decoded_payloads.push_back(decoded);
                    }
                    rx_buffer_.clear();
                }
            } else {
                rx_buffer_.push_back(b);
            }
        }
        
        return decoded_payloads;
    }
    
    std::string get_name() const override { return "cobs"; }

private:
    std::vector<uint8_t> decode_frame(const std::vector<uint8_t>& data) {
        std::vector<uint8_t> result;
        size_t read_index = 0;
        
        while (read_index < data.size()) {
            uint8_t code = data[read_index];
            if (code == 0) break; // Should not happen in valid COBS payload (0 is delimiter)
            if (read_index + code > data.size() && code != 1) return {}; // Malformed

            read_index++;
            for (int i = 1; i < code; i++) {
                result.push_back(data[read_index++]);
            }
            if (code < 0xFF && read_index < data.size()) {
                result.push_back(0);
            }
        }
        return result;
    }
};

} // namespace tarang_radio_driver
