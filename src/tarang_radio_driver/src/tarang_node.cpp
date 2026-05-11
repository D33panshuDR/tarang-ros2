#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/string.hpp>
#include "tarang_msgs/msg/tarang_message.hpp"
#include "tarang_msgs/srv/tarang_config.hpp"
#include "tarang_radio_driver/serial_port.hpp"
#include "tarang_radio_driver/cobs_protocol.hpp"

#include <memory>
#include <string>
#include <thread>
#include <atomic>
#include <mutex>
#include <chrono>

using namespace std::chrono_literals;

namespace tarang_radio_driver {

class TarangNode : public rclcpp::Node {
public:
    TarangNode() : Node("tarang_node"), is_listening_(false) {
        // Declare and get parameters
        this->declare_parameter("usb_port", "/dev/ttyUSB0");
        this->declare_parameter("baud_rate", 9600);
        this->declare_parameter("protocol", "cobs");
        rcl_interfaces::msg::ParameterDescriptor desc;
        desc.dynamic_typing = true;

        this->declare_parameter("my_addr", rclcpp::ParameterValue("1000"), desc);
        this->declare_parameter("dest_addr", rclcpp::ParameterValue("2000"), desc);
        this->declare_parameter("channel", rclcpp::ParameterValue("01"), desc);
        this->declare_parameter("pan_id", rclcpp::ParameterValue("1234"), desc);

        auto port = this->get_parameter("usb_port").as_string();
        auto baud = this->get_parameter("baud_rate").as_int();
        auto protocol_type = this->get_parameter("protocol").as_string();
        
        my_addr_ = this->get_parameter("my_addr").value_to_string();
        dest_addr_ = this->get_parameter("dest_addr").value_to_string();
        channel_ = this->get_parameter("channel").value_to_string();
        pan_id_ = this->get_parameter("pan_id").value_to_string();

        // Initialize Protocol
        if (protocol_type == "cobs") {
            protocol_ = std::make_unique<CobsProtocol>();
            RCLCPP_INFO(this->get_logger(), "Selected COBS protocol");
        } else {
            RCLCPP_WARN(this->get_logger(), "Unknown protocol '%s', falling back to COBS", protocol_type.c_str());
            protocol_ = std::make_unique<CobsProtocol>();
        }

        // Initialize Serial Port
        try {
            serial_ = std::make_unique<SerialPort>(port, baud);
            RCLCPP_INFO(this->get_logger(), "Opened serial port %s at %d baud", port.c_str(), baud);
        } catch (const std::exception& e) {
            RCLCPP_FATAL(this->get_logger(), "Failed to open serial port: %s", e.what());
            throw;
        }

        // Wait for DTR reset
        RCLCPP_INFO(this->get_logger(), "Waiting 2s for Arduino bootloader (DTR auto-reset)...");
        std::this_thread::sleep_for(std::chrono::seconds(2));

        // Configure radio (skip baud rate config on startup to avoid connection drop)
        if (!configure_radio(my_addr_, dest_addr_, channel_, pan_id_, "")) {
            RCLCPP_WARN(this->get_logger(), "Configuration might have failed. Continuing anyway.");
        }

        // Setup ROS Interfaces
        tx_sub_ = this->create_subscription<tarang_msgs::msg::TarangMessage>(
            "~/tx", 10, std::bind(&TarangNode::tx_callback, this, std::placeholders::_1));

        rx_pub_ = this->create_publisher<tarang_msgs::msg::TarangMessage>(
            "~/rx", 10);

        config_srv_ = this->create_service<tarang_msgs::srv::TarangConfig>(
            "~/config", std::bind(&TarangNode::config_callback, this, std::placeholders::_1, std::placeholders::_2));

        // Start listening thread
        is_listening_ = true;
        rx_thread_ = std::thread(&TarangNode::rx_loop, this);
    }

    ~TarangNode() {
        is_listening_ = false;
        if (rx_thread_.joinable()) {
            rx_thread_.join();
        }
    }

private:
    std::unique_ptr<SerialPort> serial_;
    std::unique_ptr<ProtocolBase> protocol_;
    
    std::string my_addr_;
    std::string dest_addr_;
    std::string channel_;

    std::string pan_id_;

    rclcpp::Subscription<tarang_msgs::msg::TarangMessage>::SharedPtr tx_sub_;
    rclcpp::Publisher<tarang_msgs::msg::TarangMessage>::SharedPtr rx_pub_;
    rclcpp::Service<tarang_msgs::srv::TarangConfig>::SharedPtr config_srv_;

    std::thread rx_thread_;
    std::atomic<bool> is_listening_;
    std::mutex serial_mutex_;

    bool send_at_command(const std::string& cmd, std::string& response, bool expect_response = true) {
        std::vector<uint8_t> tx_data(cmd.begin(), cmd.end());
        tx_data.push_back('\r');
        
        serial_->writeBytes(tx_data);
        std::this_thread::sleep_for(100ms); // Hardware processing time
        
        if (expect_response) {
            auto rx_data = serial_->readBytes(1024);
            response = std::string(rx_data.begin(), rx_data.end());
        }
        return true;
    }

    std::string clean_at_response(const std::string& raw) {
        std::string cleaned;
        for (char c : raw) {
            if (c == '\r' || c == '\n') continue;
            cleaned += c;
        }
        size_t ok_pos = cleaned.find("OK");
        if (ok_pos != std::string::npos) {
            cleaned.erase(ok_pos, 2);
        }
        if (!cleaned.empty()) {
            cleaned.erase(0, cleaned.find_first_not_of(" \t"));
            size_t end_pos = cleaned.find_last_not_of(" \t");
            if (end_pos != std::string::npos) {
                cleaned.erase(end_pos + 1);
            }
        }
        return cleaned;
    }

    bool fetch_configuration(tarang_msgs::srv::TarangConfig::Response& response) {
        std::lock_guard<std::mutex> lock(serial_mutex_);
        serial_->flush();
        
        // Enter AT mode
        for (int i = 0; i < 3; i++) {
            serial_->writeBytes({'+'});
            std::this_thread::sleep_for(100ms);
        }
        std::this_thread::sleep_for(100ms);
        serial_->readBytes(256); // clear response
        
        std::string raw_resp;
        
        send_at_command("ATNMY", raw_resp);
        response.my_addr = clean_at_response(raw_resp);
        
        send_at_command("ATNDA", raw_resp);
        response.dest_addr = clean_at_response(raw_resp);
        
        send_at_command("ATNCH", raw_resp);
        response.channel = clean_at_response(raw_resp);
        
        send_at_command("ATNPI", raw_resp);
        response.pan_id = clean_at_response(raw_resp);
        
        send_at_command("ATSBD", raw_resp);
        response.baud_rate = clean_at_response(raw_resp);
        
        send_at_command("ATGEX", raw_resp);
        std::this_thread::sleep_for(500ms);
        
        return true;
    }

    bool configure_radio(const std::string& my_addr, const std::string& dest_addr, 
                         const std::string& channel, const std::string& pan_id, 
                         const std::string& baud_rate) {
        std::lock_guard<std::mutex> lock(serial_mutex_);
        
        RCLCPP_INFO(this->get_logger(), "Entering command mode...");
        serial_->flush();
        
        // Guard time for AT sequence
        for (int i = 0; i < 3; i++) {
            serial_->writeBytes({'+'});
            std::this_thread::sleep_for(100ms);
        }
        std::this_thread::sleep_for(100ms);
        
        auto resp = serial_->readBytes(256);
        std::string resp_str(resp.begin(), resp.end());
        if (resp_str.find("OK") == std::string::npos) {
            RCLCPP_WARN(this->get_logger(), "Failed to enter AT mode cleanly. Response: %s", resp_str.c_str());
        }

        std::string response;
        
        if (!my_addr.empty()) {
            send_at_command("ATNMY" + my_addr, response);
            RCLCPP_INFO(this->get_logger(), "ATNMY (%s) Response: %s", my_addr.c_str(), response.c_str());
        }
        
        if (!dest_addr.empty()) {
            send_at_command("ATNDA" + dest_addr, response);
            RCLCPP_INFO(this->get_logger(), "ATNDA (%s) Response: %s", dest_addr.c_str(), response.c_str());
        }
        
        if (!channel.empty()) {
            send_at_command("ATNCH" + channel, response);
            RCLCPP_INFO(this->get_logger(), "ATNCH (%s) Response: %s", channel.c_str(), response.c_str());
        }

        if (!pan_id.empty()) {
            send_at_command("ATNPI" + pan_id, response);
            RCLCPP_INFO(this->get_logger(), "ATNPI (%s) Response: %s", pan_id.c_str(), response.c_str());
        }

        if (!baud_rate.empty()) {
            send_at_command("ATSBD" + baud_rate, response);
            RCLCPP_INFO(this->get_logger(), "ATSBD (%s) Response: %s", baud_rate.c_str(), response.c_str());
        }
        
        send_at_command("ATGWR", response);
        RCLCPP_INFO(this->get_logger(), "ATGWR Response: %s", response.c_str());
        
        send_at_command("ATGEX", response);
        RCLCPP_INFO(this->get_logger(), "ATGEX Response: %s", response.c_str());
        
        std::this_thread::sleep_for(500ms); // Reboot/switch guard
        return true;
    }

    void tx_callback(const tarang_msgs::msg::TarangMessage::SharedPtr msg) {
        if (msg->data.empty()) return;

        auto framed = protocol_->encode(msg->data);
        
        std::lock_guard<std::mutex> lock(serial_mutex_);
        serial_->writeBytes(framed);
    }

    void config_callback(const std::shared_ptr<tarang_msgs::srv::TarangConfig::Request> request,
                         std::shared_ptr<tarang_msgs::srv::TarangConfig::Response> response) {
        
        if (!request->get_only) {
            // Apply new configuration
            bool success = configure_radio(request->my_addr, request->dest_addr, request->channel, request->pan_id, request->baud_rate);
            if (!success) {
                response->success = false;
                response->message = "Failed to update configuration";
                return;
            }
        }

        // Fetch from device to populate the response
        bool fetch_ok = fetch_configuration(*response);
        if (fetch_ok) {
            response->success = true;
            response->message = request->get_only ? "Current configuration fetched from device" : "Configuration updated and verified";
            
            // update local cache optionally
            my_addr_ = response->my_addr;
            dest_addr_ = response->dest_addr;
            channel_ = response->channel;
            pan_id_ = response->pan_id;
        } else {
            response->success = false;
            response->message = "Failed to fetch configuration from device";
        }
    }

    void rx_loop() {
        while (rclcpp::ok() && is_listening_) {
            std::vector<uint8_t> bytes;
            {
                std::lock_guard<std::mutex> lock(serial_mutex_);
                bytes = serial_->readBytes(1024);
            }

            if (!bytes.empty()) {
                auto payloads = protocol_->decode(bytes);
                for (const auto& payload : payloads) {
                    auto msg = tarang_msgs::msg::TarangMessage();
                    msg.data = payload;
                    rx_pub_->publish(msg);
                }
            }
            
            // Sleep briefly to avoid pegging the CPU
            std::this_thread::sleep_for(1ms);
        }
    }
};

} // namespace tarang_radio_driver

int main(int argc, char **argv) {
    rclcpp::init(argc, argv);
    auto node = std::make_shared<tarang_radio_driver::TarangNode>();
    rclcpp::spin(node);
    rclcpp::shutdown();
    return 0;
}
