#ifndef CAN_ROS_BRIDGE_H
#define CAN_ROS_BRIDGE_H

#include <ros/ros.h>
#include <can_msgs/Frame.h>
#include <std_msgs/UInt8MultiArray.h>

/**
 * @brief CAN-ROS桥接类
 * 
 * 该类实现ROS与STM32之间的通信桥接，负责：
 * - 接收ROS控制命令并转换为CAN帧发送
 * - 接收STM32响应帧并转换为ROS消息发布
 * 
 * 数据格式说明：
 * - 发送到STM32: [手指ID(1), 自由度类型(1), 数值(1), 持续时间高字节(1), 持续时间低字节(1)]
 * - 接收来自STM32: [状态(1), 手指ID(1), 自由度类型(1), 数值(1), 持续时间高字节(1), 持续时间低字节(1)]
 */
class CANRosBridge {
public:
    /**
     * @brief 构造函数，初始化ROS发布者和订阅者
     */
    CANRosBridge();
    
    /**
     * @brief 析构函数
     */
    ~CANRosBridge();

private:
    /**
     * @brief CAN消息接收回调函数
     * @param msg 接收到的CAN帧消息
     */
    void canReceiveCallback(const can_msgs::Frame::ConstPtr& msg);
    
    /**
     * @brief 手部命令接收回调函数
     * @param msg 接收到的控制命令消息
     */
    void commandCallback(const std_msgs::UInt8MultiArray::ConstPtr& msg);
    
    /**
     * @brief 发送CAN帧
     * @param id CAN帧ID
     * @param data 数据载荷
     */
    void sendCANFrame(uint32_t id, const std::vector<uint8_t>& data);
    
    /**
     * @brief 处理来自STM32的响应帧
     * @param frame 接收到的CAN响应帧
     */
    void processResponse(const can_msgs::Frame& frame);

    // ROS节点句柄
    ros::NodeHandle nh_;
    
    // 订阅者：接收原始CAN帧
    ros::Subscriber can_sub_;
    
    // 订阅者：接收手部控制命令
    ros::Subscriber command_sub_;
    
    // 发布者：发送CAN帧到CAN总线
    ros::Publisher can_pub_;
    
    // 发布者：发布手部响应状态
    ros::Publisher response_pub_;

    // CAN ID配置常量
    static const uint32_t ROS_CAN_ID_RX = 0x100;  // 发送给STM32的命令ID
    static const uint32_t ROS_CAN_ID_TX = 0x101;  // 接收STM32响应的ID
};

#endif // CAN_ROS_BRIDGE_H