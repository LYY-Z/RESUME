#include "dexterous_hand_can/can_ros_bridge.h"
#include <iostream>

// 响应状态码定义
const uint8_t RESPONSE_SUCCESS = 0xFF;
const uint8_t RESPONSE_ERROR = 0xFE;

// 错误类型定义
const uint8_t ERROR_INVALID_FINGER_ID = 0x01;
const uint8_t ERROR_INVALID_FREEDOM_TYPE = 0x02;

CANRosBridge::CANRosBridge() {
    can_sub_ = nh_.subscribe("/received_messages", 1000, &CANRosBridge::canReceiveCallback, this);
    command_sub_ = nh_.subscribe("/hand_command", 1000, &CANRosBridge::commandCallback, this);
    can_pub_ = nh_.advertise<can_msgs::Frame>("/sent_messages", 1000);
    response_pub_ = nh_.advertise<std_msgs::UInt8MultiArray>("/hand_response", 1000);

    ROS_INFO("CAN ROS Bridge initialized successfully");
    ROS_INFO("Command format: [finger_id, freedom_type, value, duration_high, duration_low]");
}

CANRosBridge::~CANRosBridge() {
}

void CANRosBridge::commandCallback(const std_msgs::UInt8MultiArray::ConstPtr& msg) {
    // 需要5个字节: [finger_id, freedom_type, value, duration_high, duration_low]
    if (msg->data.size() < 5) {
        ROS_ERROR("Invalid command format. Need 5 bytes: [finger_id, freedom_type, value, duration_high, duration_low]");
        return;
    }

    uint8_t finger_id = msg->data[0];
    uint8_t freedom_type = msg->data[1];
    uint8_t value = msg->data[2];
    uint8_t duration_high = msg->data[3];
    uint8_t duration_low = msg->data[4];
    uint16_t duration_ms = (duration_high << 8) | duration_low;

    // 验证参数
    if (finger_id > 3) {
        ROS_WARN("Finger ID %d out of range (0-3)", finger_id);
    }
    if (freedom_type > 1) {
        ROS_WARN("Freedom type %d out of range (0-1)", freedom_type);
    }
    if (value > 100) {
        ROS_WARN("Value %d out of range (0-100)", value);
        value = 100;
    }
    if (duration_ms > 1000) {
        ROS_WARN("Duration %dms out of range (0-1000)", duration_ms);
        duration_ms = 1000;
        duration_high = (duration_ms >> 8) & 0xFF;
        duration_low = duration_ms & 0xFF;
    }

    // 直接转发5字节数据到STM32
    std::vector<uint8_t> can_data = {
        finger_id, freedom_type, value, duration_high, duration_low, 0x00, 0x00, 0x00
    };

    sendCANFrame(ROS_CAN_ID_RX, can_data);

    ROS_INFO("Command sent - Finger: %d, Type: %d, Value: %d%%, Duration: %dms", 
             finger_id, freedom_type, value, duration_ms);
}

void CANRosBridge::canReceiveCallback(const can_msgs::Frame::ConstPtr& msg) {
    if (msg->id == ROS_CAN_ID_TX) {
        processResponse(*msg);
    }
}

void CANRosBridge::processResponse(const can_msgs::Frame& frame) {
    if (frame.dlc < 2) {
        ROS_WARN("Invalid response frame length: %d", frame.dlc);
        return;
    }

    uint8_t status = frame.data[0];

    // 根据状态码处理不同的响应格式
    if (status == RESPONSE_SUCCESS) {
        // 成功响应格式: [0xFF, finger_id, freedom_type, value, duration_high, duration_low, 0x00, 0x00]
        if (frame.dlc < 6) {
            ROS_WARN("Invalid success response frame length: %d", frame.dlc);
            return;
        }

        uint8_t finger_id = frame.data[1];
        uint8_t freedom_type = frame.data[2];
        uint8_t value = frame.data[3];
        uint8_t duration_high = frame.data[4];
        uint8_t duration_low = frame.data[5];
        uint16_t duration_ms = (duration_high << 8) | duration_low;

        // 发布6字节成功响应消息
        std_msgs::UInt8MultiArray response_msg;
        response_msg.data = {status, finger_id, freedom_type, value, duration_high, duration_low};
        response_pub_.publish(response_msg);

        ROS_INFO("Success Response - Finger: %d, Type: %d, Value: %d%%, Duration: %dms", 
                 finger_id, freedom_type, value, duration_ms);

    } else if (status == RESPONSE_ERROR) {
        // 错误响应格式: [0xFE, error_value, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00]
        uint8_t error_value = frame.data[1];

        // 发布2字节错误响应消息
        std_msgs::UInt8MultiArray response_msg;
        response_msg.data = {status, error_value};
        response_pub_.publish(response_msg);

        ROS_WARN("Error Response - Status: 0x%02X, Error Value: 0x%02X", status, error_value);
        
        // 根据错误值提供更详细的错误信息
        switch (error_value) {
            case ERROR_INVALID_FINGER_ID:
                ROS_WARN("Error: Invalid finger ID");
                break;
            case ERROR_INVALID_FREEDOM_TYPE:
                ROS_WARN("Error: Invalid freedom type");
                break;
            default:
                ROS_WARN("Error: Unknown error type");
                break;
        }
    } else {
        ROS_WARN("Unknown response status: 0x%02X", status);
    }
}

void CANRosBridge::sendCANFrame(uint32_t id, const std::vector<uint8_t>& data) {
    can_msgs::Frame can_frame;
    can_frame.id = id;
    can_frame.dlc = data.size();
    can_frame.is_rtr = false;
    can_frame.is_extended = false;
    can_frame.is_error = false;

    for (size_t i = 0; i < data.size() && i < 8; ++i) {
        can_frame.data[i] = data[i];
    }

    can_pub_.publish(can_frame);
}

int main(int argc, char** argv) {
    ros::init(argc, argv, "can_ros_bridge");
    CANRosBridge bridge;
    ros::spin();
    return 0;
}