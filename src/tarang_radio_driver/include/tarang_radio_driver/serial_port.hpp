#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <stdexcept>

namespace tarang_radio_driver {

class SerialPort {
public:
    explicit SerialPort(const std::string& port_name, int baud_rate = 9600);
    ~SerialPort();

    // Disable copy
    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    void writeBytes(const std::vector<uint8_t>& data);
    std::vector<uint8_t> readBytes(size_t max_bytes = 1024);
    void flush();
    
private:
    int fd_;
    std::string port_name_;
};

} // namespace tarang_radio_driver
