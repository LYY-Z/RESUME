cmake_minimum_required(VERSION 3.5)
project(rf2o_laser_odometry)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 14)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(Eigen3 REQUIRED)

include_directories(
  include
  ${Eigen3_INCLUDE_DIRS}
  /usr/include/eigen3/Eigen 
  /usr/include/eigen3/unsupported
)

ament_export_include_directories(include)

add_executable(rf2o_laser_odometry_node src/CLaserOdometry2D.cpp src/CLaserOdometry2DNode.cpp)
ament_target_dependencies(rf2o_laser_odometry_node rclcpp sensor_msgs nav_msgs geometry_msgs)

install(TARGETS rf2o_laser_odometry_node
  DESTINATION lib/${PROJECT_NAME}
)

install(DIRECTORY include/
  DESTINATION include/
)

ament_package()
