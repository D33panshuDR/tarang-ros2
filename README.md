# Tarang UT20 ROS 2 Package

ROS 2 driver for the **Tarang UT20** sub-GHz wireless transparent serial radio module.

---

## 1. Tarang UT20 Module Overview

The Tarang UT20 is a sub-GHz wireless module designed for transparent serial data transmission. It acts as a wireless bridge: data entering the UART `DIN` pin is transmitted over the air, and received RF data is outputted via the `DOUT` pin.

### Key Hardware Specifications
* **Operating Frequency:** 865MHz – 867MHz 
* **Channelization:** Supports 9 frequency channels with 200 KHz spacing.
* **Transmission Power:** 13 dBm typical output.
* **Operating Voltage:** 3.3V
* **Sensitivity:** -105 dBm at 50 kbps
* **Duplexing:** **Half-duplex**. It uses a single frequency channel and one antenna. Rapid toggling between RX and TX or simultaneous transmission from two nodes can lead to RF collisions and corrupted data.

### Configuration
The module operates in transparent data mode by default but can be configured using AT commands (e.g., `+++` to enter command mode, `ATNMY1000` to set the source address).

| Command | Parameter | Purpose |
| --- | --- | --- |
| **ATNPI** | PAN ID | Defines the network ID. Only modules with the same PAN ID can communicate.

 |
| **ATNCH** | Channel | Sets the frequency. Must match across all nodes in a network.

 |
| **ATNMY** | Source Addr | The unique 16-bit ID for "this" module.

 |
| **ATNDA** | Dest Addr | The ID of the target module. Set to `FFFF` for broadcast.

 |
| **ATSBD** | Baud Rate | Sets the UART speed (e.g., `3` for 9600).

 |
| **ATGWR** | Write | Saves current settings to non-volatile memory.

 |
| **ATGEX** | Exit | Exits command mode and enters transparent data mode.

 |


---

## 2. ROS 2 Implementation Architecture

This workspace is divided into two packages:

1. **`tarang_msgs`**: Contains the custom ROS 2 interfaces.
   * `msg/TarangMessage.msg`: Uses a dynamic `uint8[] data` payload. This allows the driver to be completely protocol-agnostic. It just passes bytes.
   * `srv/TarangConfig.srv`: A service to dynamically query or update the radio's configuration (Source Address, Destination Address, Channel).

2. **`tarang_radio_driver`**: The core C++ driver.
   * **`tarang_node`**: A threaded C++ node that maintains a continuous, non-blocking serial reading loop. When a payload is completed, it publishes it. When you publish to the node, it instantly encodes and writes to the serial port.
   * **Thread Safety**: Configuration changes via the ROS service automatically and safely suspend the background reading thread, execute the AT commands, and resume seamlessly.

---

## 3. Running the Node

You can run the node using `ros2 run`. The node accepts several configuration parameters.

```bash
# Example: Launch Node A
ros2 run tarang_radio_driver tarang_radio_node --ros-args \
    -p usb_port:=/dev/ttyUSB0 \
    -p baud_rate:=9600 \
    -p protocol:="cobs" \
    -p my_addr:="1000" \
    -p dest_addr:="2000" \
    -p channel:="01"
```
or if using pixi

```bash
pixi run spawn_tarang --usb-port /dev/ttyACM0 --my-addr "1000" --dest-addr "2000" --channel "01" --baud-rate 9600 --protocol "cobs"
```
---


## 4. Interacting via Topics

The node exposes two local topics:
* `~/tx` (Subscribes): Data written here is encoded and transmitted over RF.
* `~/rx` (Publishes): Data received over RF is decoded and published here.

### Publishing Data (`ros2 topic pub`)
Because the payload is a raw byte array (`uint8[]`), you send data as an array of integers.
```bash
# Send the string "HELLO" (ASCII: 72, 69, 76, 76, 79)
ros2 topic pub --once /tarang_node/tx tarang_msgs/msg/TarangMessage "{data: [72, 69, 76, 76, 79]}"
```

### Echoing Received Data (`ros2 topic echo`)
To monitor incoming RF data streams:
```bash
ros2 topic echo /tarang_node/rx
```

---

## 5. Changing Configuration Dynamically via Services

You do not need to restart the ROS 2 node to change who the radio is talking to. You can use the `/tarang_node/config` service.

### View Current Configuration
```bash
ros2 service call /tarang_node/config tarang_msgs/srv/TarangConfig "{get_only: true}"
```

### Update Configuration
You can update `my_addr`, `dest_addr`, `channel`, `pan_id`, and `baud_rate`. If any parameter is left empty (`''`), it will not be modified on the device.

```bash
# Change destination address to 3000, switch to channel 02, set PAN ID to 1234
ros2 service call /tarang_node/config tarang_msgs/srv/TarangConfig "{my_addr: '1000', dest_addr: '3000', channel: '02', pan_id: '1234', baud_rate: '', get_only: false}"
```
*Note: The node will automatically pause listening, enter AT command mode, update the non-volatile memory, and seamlessly resume operation. The response will contain the newly fetched configuration from the device.*

---

## 6. How to Change or Add a Protocol (COBS, MAVLink, etc.)

Because Serial UART is a continuous stream of bits, we must "frame" the data to know where a message starts and ends. 

By default, the driver uses **COBS (Consistent Overhead Byte Stuffing)**. 

### Changing the Protocol at Runtime
If multiple protocols are implemented in the source code, you can switch between them at launch:
```bash
ros2 run tarang_radio_driver tarang_radio_node --ros-args -p protocol:="mavlink"
```

### Adding a New Protocol (e.g., MAVLink)
The C++ driver is designed with a **Strategy Pattern**. To add a custom protocol:

1. **Create a Header:** Implement the `ProtocolBase` interface.
   ```cpp
   // src/tarang_radio_driver/include/tarang_radio_driver/mavlink_protocol.hpp
   #pragma once
   #include "protocol_base.hpp"

   namespace tarang_radio_driver {
   class MavlinkProtocol : public ProtocolBase {
   public:
       std::vector<uint8_t> encode(const std::vector<uint8_t>& payload) override {
           // Implement MAVLink encapsulation here
       }

       std::vector<std::vector<uint8_t>> decode(const std::vector<uint8_t>& data) override {
           // Implement MAVLink parsing and CRC checking here
       }
       
       std::string get_name() const override { return "mavlink"; }
   };
   }
   ```

2. **Register it in the Node:** Open `src/tarang_radio_driver/src/tarang_node.cpp` and add it to the initialization logic:
   ```cpp
   #include "tarang_radio_driver/mavlink_protocol.hpp"

   // ... inside TarangNode constructor:
   if (protocol_type == "cobs") {
       protocol_ = std::make_unique<CobsProtocol>();
   } else if (protocol_type == "mavlink") {
       protocol_ = std::make_unique<MavlinkProtocol>();
   } else {
       // fallback
   }
   ```

3. **Rebuild the workspace:**
   ```bash
   pixi run build
   ```


