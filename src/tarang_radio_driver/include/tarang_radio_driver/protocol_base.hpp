#pragma once

#include <vector>
#include <cstdint>
#include <memory>
#include <string>

namespace tarang_radio_driver {

class ProtocolBase {
public:
    virtual ~ProtocolBase() = default;

    /**
     * @brief Encode a payload into a framed byte stream ready for transmission
     * @param payload The raw data to send
     * @return The framed data
     */
    virtual std::vector<uint8_t> encode(const std::vector<uint8_t>& payload) = 0;

    /**
     * @brief Feed bytes into the protocol decoder and extract framed payloads
     * @param data The incoming stream of bytes
     * @return A list of completely decoded payloads (if any frames were completed)
     */
    virtual std::vector<std::vector<uint8_t>> decode(const std::vector<uint8_t>& data) = 0;
    
    /**
     * @brief Get protocol name
     */
    virtual std::string get_name() const = 0;
};

} // namespace tarang_radio_driver
