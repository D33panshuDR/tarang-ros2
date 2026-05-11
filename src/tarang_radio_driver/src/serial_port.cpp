#include "tarang_radio_driver/serial_port.hpp"

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <system_error>
#include <cstring>

namespace tarang_radio_driver {

SerialPort::SerialPort(const std::string& port_name, int baud_rate) 
    : fd_(-1), port_name_(port_name) {
    
    fd_ = open(port_name.c_str(), O_RDWR | O_NOCTTY | O_SYNC);
    if (fd_ < 0) {
        throw std::system_error(errno, std::system_category(), "Error opening serial port: " + port_name);
    }

    struct termios tty;
    if (tcgetattr(fd_, &tty) != 0) {
        close(fd_);
        throw std::system_error(errno, std::system_category(), "Error from tcgetattr");
    }

    speed_t speed;
    switch (baud_rate) {
        case 9600: speed = B9600; break;
        case 19200: speed = B19200; break;
        case 38400: speed = B38400; break;
        case 57600: speed = B57600; break;
        case 115200: speed = B115200; break;
        default: speed = B9600; break; // Default fallback
    }

    cfsetospeed(&tty, speed);
    cfsetispeed(&tty, speed);

    tty.c_cflag |= (CLOCAL | CREAD);    // Ignore modem controls, enable reading
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;                 // 8-bit characters
    tty.c_cflag &= ~PARENB;             // No parity bit
    tty.c_cflag &= ~CSTOPB;             // Only need 1 stop bit
    tty.c_cflag &= ~CRTSCTS;            // No hardware flow control

    tty.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
    tty.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN); // Pure binary mode
    tty.c_oflag &= ~OPOST;

    tty.c_cc[VMIN] = 0;                 // Non-blocking read...
    tty.c_cc[VTIME] = 1;                // ...with 100ms timeout

    if (tcsetattr(fd_, TCSANOW, &tty) != 0) {
        close(fd_);
        throw std::system_error(errno, std::system_category(), "Error from tcsetattr");
    }
}

SerialPort::~SerialPort() {
    if (fd_ >= 0) {
        close(fd_);
    }
}

void SerialPort::writeBytes(const std::vector<uint8_t>& data) {
    if (data.empty()) return;
    
    ssize_t written = write(fd_, data.data(), data.size());
    if (written < 0) {
        throw std::system_error(errno, std::system_category(), "Failed to write to serial port");
    }
    tcdrain(fd_); // Wait until all bytes are transmitted
}

std::vector<uint8_t> SerialPort::readBytes(size_t max_bytes) {
    std::vector<uint8_t> buffer(max_bytes);
    ssize_t n = read(fd_, buffer.data(), max_bytes);
    
    if (n > 0) {
        buffer.resize(n);
        return buffer;
    }
    return {};
}

void SerialPort::flush() {
    tcflush(fd_, TCIOFLUSH);
}

} // namespace tarang_radio_driver
