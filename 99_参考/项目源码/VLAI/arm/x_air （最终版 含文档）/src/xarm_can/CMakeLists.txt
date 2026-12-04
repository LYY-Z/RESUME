# Copyright 2025 vlai.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

cmake_minimum_required(VERSION 3.22)
project(xarm_can VERSION 1.1.0)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Testing support
include(CTest)

include(GNUInstallDirs)

# Create the main library
add_library(
  xarm_can
  src/xarm/can/socket/arm_component.cpp
  src/xarm/can/socket/gripper_component.cpp
  src/xarm/can/socket/xarm.cpp
  src/xarm/canbus/can_device_collection.cpp
  src/xarm/canbus/can_socket.cpp
  src/xarm/damiao_motor/dm_motor.cpp
  src/xarm/damiao_motor/dm_motor_control.cpp
  src/xarm/damiao_motor/dm_motor_device.cpp
  src/xarm/damiao_motor/dm_motor_device_collection.cpp)
set_target_properties(
  xarm_can
  PROPERTIES POSITION_INDEPENDENT_CODE ON
             VERSION ${PROJECT_VERSION}
             SOVERSION ${PROJECT_VERSION_MAJOR})
set(USE_FILE_SET_HEADERS FALSE)
# Meson doesn't support FILE_SET TYPE HEADERS...
# if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.23)
#   set(USE_FILE_SET_HEADERS TRUE)
# endif()
if(USE_FILE_SET_HEADERS)
  target_sources(
    xarm_can
    PUBLIC FILE_SET
           HEADERS
           TYPE
           HEADERS
           BASE_DIRS
           include
           FILES
           include/xarm/can/socket/arm_component.hpp
           include/xarm/can/socket/gripper_component.hpp
           include/xarm/can/socket/xarm.hpp
           include/xarm/canbus/can_device.hpp
           include/xarm/canbus/can_device_collection.hpp
           include/xarm/canbus/can_socket.hpp
           include/xarm/damiao_motor/dm_motor.hpp
           include/xarm/damiao_motor/dm_motor_constants.hpp
           include/xarm/damiao_motor/dm_motor_control.hpp
           include/xarm/damiao_motor/dm_motor_device.hpp
           include/xarm/damiao_motor/dm_motor_device_collection.hpp)
  install(
    TARGETS xarm_can
    EXPORT xarm_can_export
    FILE_SET HEADERS)
else()
  target_include_directories(
    xarm_can PRIVATE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
  install(TARGETS xarm_can EXPORT xarm_can_export)
endif()

# CMake package
set(INSTALL_CMAKE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/XArmCAN)
install(
  EXPORT xarm_can_export
  DESTINATION ${INSTALL_CMAKE_DIR}
  NAMESPACE XArmCAN::
  FILE XArmCANTargets.cmake)
include(CMakePackageConfigHelpers)
configure_package_config_file(
  XArmCANConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/XArmCANConfig.cmake
  INSTALL_DESTINATION ${INSTALL_CMAKE_DIR})
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/XArmCANVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/XArmCANConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/XArmCANVersion.cmake
        DESTINATION ${INSTALL_CMAKE_DIR})

# pkg-config package
if(IS_ABSOLUTE "${CMAKE_INSTALL_INCLUDEDIR}")
  set(PKG_CONFIG_INCLUDEDIR "${CMAKE_INSTALL_INCLUDEDIR}")
else()
  set(PKG_CONFIG_INCLUDEDIR "\${prefix}/${CMAKE_INSTALL_INCLUDEDIR}")
endif()
if(IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
  set(PKG_CONFIG_LIBDIR "${CMAKE_INSTALL_LIBDIR}")
else()
  set(PKG_CONFIG_LIBDIR "\${prefix}/${CMAKE_INSTALL_LIBDIR}")
endif()
configure_file(xarm-can.pc.in ${CMAKE_CURRENT_BINARY_DIR}/xarm-can.pc
               @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/xarm-can.pc
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)

add_library(
  xarm_can_sdk SHARED
  sdk/src/xarm_can_sdk.cpp)
target_include_directories(
  xarm_can_sdk
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/sdk/include>
    $<INSTALL_INTERFACE:include>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(xarm_can_sdk PRIVATE xarm_can)
set_target_properties(
  xarm_can_sdk
  PROPERTIES VERSION ${PROJECT_VERSION}
             SOVERSION ${PROJECT_VERSION_MAJOR})

install(TARGETS xarm_can_sdk EXPORT xarm_can_export DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES sdk/include/xarm_can_sdk.h sdk/include/xarm_sdk_export.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES sdk/examples/sdk_cpp_basic_test.cpp sdk/examples/sdk_python_basic_test.py
        DESTINATION examples)

set(XARM_CAN_LIBEXEC_DIR "${CMAKE_INSTALL_LIBEXECDIR}")

# Install all setup scripts (.sh/.py)
file(GLOB XARM_CAN_SETUP_SCRIPTS CONFIGURE_DEPENDS setup/*.sh setup/*.py)
install(PROGRAMS ${XARM_CAN_SETUP_SCRIPTS} DESTINATION ${XARM_CAN_LIBEXEC_DIR})

add_executable(xarm-diagnosis setup/xarm_can_diagnosis.cpp)
target_link_libraries(xarm-diagnosis xarm_can)

# Add tests
if(BUILD_TESTING)
  # add_subdirectory(test)
endif()
