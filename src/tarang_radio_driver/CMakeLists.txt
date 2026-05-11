cmake_minimum_required(VERSION 3.8)
project(tarang_radio_driver)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)
find_package(tarang_msgs REQUIRED)

# Include directories
include_directories(
  include
)

# Core library for serial and protocols
add_library(${PROJECT_NAME}_core
  src/serial_port.cpp
)

target_include_directories(${PROJECT_NAME}_core PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)

# Executable
add_executable(tarang_radio_node src/tarang_node.cpp)

target_link_libraries(tarang_radio_node
  ${PROJECT_NAME}_core
)

ament_target_dependencies(tarang_radio_node
  rclcpp
  std_msgs
  tarang_msgs
)

# Install rules
install(TARGETS
  ${PROJECT_NAME}_core
  tarang_radio_node
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION lib/${PROJECT_NAME}
)

install(DIRECTORY include/
  DESTINATION include
)

install(PROGRAMS
  scripts/latency_test.py
  DESTINATION lib/${PROJECT_NAME}
)

ament_package()
