#include <ros/ros.h>
#include "can_bus.h"  // 你的 CanBus 类

int main(int argc, char** argv)
{
    ros::init(argc, argv, "can_test_node");
    ros::NodeHandle nh;
    ros::NodeHandle nh_private("~");

    // 从参数读取 CAN 接口，默认 can0
    std::string can_if;
    nh_private.param<std::string>("can_interface", can_if, "can0");

    try
    {
        CanBus bus(can_if);  // 初始化 CAN 总线
        ROS_INFO("CAN bus '%s' initialized successfully.", can_if.c_str());
    }
    catch (const std::exception& ex)
    {
        ROS_ERROR("Failed to initialize CAN bus '%s': %s", can_if.c_str(), ex.what());
        return -1;
    }

    ROS_INFO("CAN test node running. Press Ctrl+C to exit.");
    ros::spin(); // 保持节点运行
    return 0;
}
