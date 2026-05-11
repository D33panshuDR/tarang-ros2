#!/usr/bin/env python3

import rclpy
from rclpy.node import Node
from tarang_msgs.msg import TarangMessage
from tarang_msgs.srv import TarangConfig

import struct
import time
import argparse
import sys

class LatencyTester(Node):
    def __init__(self, mode, node_name):
        super().__init__('latency_tester_' + node_name.replace('/', '_'))
        self.mode = mode
        self.node_name_prefix = node_name
        
        self.tx_pub = self.create_publisher(TarangMessage, f'{self.node_name_prefix}/tx', 10)
        self.rx_sub = self.create_subscription(TarangMessage, f'{self.node_name_prefix}/rx', self.rx_callback, 10)
        
        self.config_client = self.create_client(TarangConfig, f'{self.node_name_prefix}/config')
        
        if self.mode == 'sender':
            self.timer = self.create_timer(1.0, self.timer_callback)
            self.seq = 0
            self.get_logger().info('Started in Sender mode')
        else:
            self.get_logger().info('Started in Receiver mode')

    def configure_radio(self, my_addr, dest_addr):
        while not self.config_client.wait_for_service(timeout_sec=1.0):
            self.get_logger().info('service not available, waiting again...')
        
        req = TarangConfig.Request()
        req.my_addr = my_addr
        req.dest_addr = dest_addr
        req.channel = '01'
        req.get_only = False
        
        future = self.config_client.call_async(req)
        rclpy.spin_until_future_complete(self, future)
        
        if future.result() is not None:
            self.get_logger().info(f'Configuration success: {future.result().success}')
        else:
            self.get_logger().error('Exception while calling service')

    def timer_callback(self):
        msg = TarangMessage()
        
        # Pack timestamp (double, 8 bytes) and sequence number (int, 4 bytes)
        current_time = time.time()
        self.seq += 1
        
        data = struct.pack('<di', current_time, self.seq)
        msg.data = list(data)
        
        self.tx_pub.publish(msg)
        self.get_logger().info(f'Sent seq {self.seq}')

    def rx_callback(self, msg):
        if self.mode == 'receiver':
            if len(msg.data) >= 12: # 8 bytes for time, 4 for seq
                try:
                    data_bytes = bytes(msg.data[:12])
                    tx_time, seq = struct.unpack('<di', data_bytes)
                    
                    rx_time = time.time()
                    latency_ms = (rx_time - tx_time) * 1000.0
                    
                    self.get_logger().info(f'Received seq {seq} | Latency: {latency_ms:.2f} ms')
                except struct.error as e:
                    self.get_logger().error(f'Failed to unpack data: {e}')
            else:
                self.get_logger().warn('Received data too short')


def main(args=None):
    parser = argparse.ArgumentParser(description='Latency test for Tarang UT20')
    parser.add_argument('--mode', choices=['sender', 'receiver'], required=True, help='Mode to run in')
    parser.add_argument('--node-name', required=True, help='Name of the tarang node (e.g. /tarang_node_a)')
    parser.add_argument('--my-addr', required=True, help='Source address (e.g. 1000)')
    parser.add_argument('--dest-addr', required=True, help='Destination address (e.g. 2000)')
    
    # Parse only known args because ros2 run might pass extra arguments
    parsed_args, unknown = parser.parse_known_args(sys.argv[1:])
    
    rclpy.init(args=sys.argv)
    
    tester = LatencyTester(parsed_args.mode, parsed_args.node_name)
    
    # Configure the radio
    tester.configure_radio(parsed_args.my_addr, parsed_args.dest_addr)
    
    try:
        rclpy.spin(tester)
    except KeyboardInterrupt:
        pass
    finally:
        tester.destroy_node()
        rclpy.shutdown()

if __name__ == '__main__':
    main()
