#include <ros/ros.h>
#include <std_msgs/UInt8MultiArray.h>

/**
 * @brief 灵巧手测试命令发布节点
 * 测试4根手指的完整运动序列
 */
int main(int argc, char** argv) {
    ros::init(argc, argv, "hand_command_publisher");
    ros::NodeHandle nh;
    
    ros::Publisher command_pub = nh.advertise<std_msgs::UInt8MultiArray>("/hand_command", 10);
    
    ROS_INFO("Hand Command Publisher Started");
    ROS_INFO("Waiting for subscribers to connect...");
    
    // 等待订阅者连接
    ros::Duration(2.0).sleep();
    
    /**
     * @brief 命令格式: [手指ID, 自由度类型, 数值, 持续时间高字节, 持续时间低字节]
     * 手指ID: 0-大拇指, 1-食指, 2-中指, 3-无名指
     * 自由度类型: 0-开合, 1-圆周
     * 数值: 0-100 (百分比)
     * 持续时间: 2字节 (毫秒)
     */
    
    ROS_INFO("=== Starting Individual Finger Test Sequence ===");
    
    // 测试每根手指的完整序列
    std::vector<std::vector<uint8_t>> finger_test_sequences[] = {
        // 大拇指测试序列
        {
            // 开合自由度测试
            {0, 0, 0,   0x01, 0x2C},   // 完全张开，300ms
            {0, 0, 100, 0x01, 0x2C},   // 完全闭合，300ms
            {0, 0, 50,  0x01, 0x2C},   // 中间位置，300ms
            {0, 0, 25,  0x01, 0x2C},   // 25%位置，300ms
            {0, 0, 75,  0x01, 0x2C},   // 75%位置，300ms
            {0, 0, 0,   0x01, 0x2C},   // 回到张开，300ms
            
            // 圆周自由度测试
            {0, 1, 0,   0x01, 0x2C},   // 左上，300ms
            {0, 1, 25,  0x01, 0x2C},   // 右上，300ms
            {0, 1, 50,  0x01, 0x2C},   // 右下，300ms
            {0, 1, 75,  0x01, 0x2C},   // 左下，300ms
            {0, 1, 100, 0x01, 0x2C},   // 回到左上，300ms
            
            // 回到初始位置
            {0, 0, 0,   0x01, 0x2C}    // 张开位置，300ms
        },
        
        // 食指测试序列
        {
            // 开合自由度测试
            {1, 0, 0,   0x01, 0x2C},   // 完全张开，300ms
            {1, 0, 100, 0x01, 0x2C},   // 完全闭合，300ms
            {1, 0, 50,  0x01, 0x2C},   // 中间位置，300ms
            {1, 0, 20,  0x01, 0x2C},   // 20%位置，300ms
            {1, 0, 80,  0x01, 0x2C},   // 80%位置，300ms
            {1, 0, 0,   0x01, 0x2C},   // 回到张开，300ms
            
            // 圆周自由度测试
            {1, 1, 0,   0x01, 0x2C},   // 左上，300ms
            {1, 1, 25,  0x01, 0x2C},   // 右上，300ms
            {1, 1, 50,  0x01, 0x2C},   // 右下，300ms
            {1, 1, 75,  0x01, 0x2C},   // 左下，300ms
            {1, 1, 100, 0x01, 0x2C},   // 回到左上，300ms
            
            // 回到初始位置
            {1, 0, 0,   0x01, 0x2C}    // 张开位置，300ms
        },
        
        // 中指测试序列
        {
            // 开合自由度测试
            {2, 0, 0,   0x01, 0x2C},   // 完全张开，300ms
            {2, 0, 100, 0x01, 0x2C},   // 完全闭合，300ms
            {2, 0, 50,  0x01, 0x2C},   // 中间位置，300ms
            {2, 0, 30,  0x01, 0x2C},   // 30%位置，300ms
            {2, 0, 70,  0x01, 0x2C},   // 70%位置，300ms
            {2, 0, 0,   0x01, 0x2C},   // 回到张开，300ms
            
            // 圆周自由度测试
            {2, 1, 0,   0x01, 0x2C},   // 左上，300ms
            {2, 1, 25,  0x01, 0x2C},   // 右上，300ms
            {2, 1, 50,  0x01, 0x2C},   // 右下，300ms
            {2, 1, 75,  0x01, 0x2C},   // 左下，300ms
            {2, 1, 100, 0x01, 0x2C},   // 回到左上，300ms
            
            // 回到初始位置
            {2, 0, 0,   0x01, 0x2C}    // 张开位置，300ms
        },
        
        // 无名指测试序列
        {
            // 开合自由度测试
            {3, 0, 0,   0x01, 0x2C},   // 完全张开，300ms
            {3, 0, 100, 0x01, 0x2C},   // 完全闭合，300ms
            {3, 0, 50,  0x01, 0x2C},   // 中间位置，300ms
            {3, 0, 40,  0x01, 0x2C},   // 40%位置，300ms
            {3, 0, 60,  0x01, 0x2C},   // 60%位置，300ms
            {3, 0, 0,   0x01, 0x2C},   // 回到张开，300ms
            
            // 圆周自由度测试
            {3, 1, 0,   0x01, 0x2C},   // 左上，300ms
            {3, 1, 25,  0x01, 0x2C},   // 右上，300ms
            {3, 1, 50,  0x01, 0x2C},   // 右下，300ms
            {3, 1, 75,  0x01, 0x2C},   // 左下，300ms
            {3, 1, 100, 0x01, 0x2C},   // 回到左上，300ms
            
            // 回到初始位置
            {3, 0, 0,   0x01, 0x2C}    // 张开位置，300ms
        }
    };
    
    const char* finger_names[] = {"Thumb", "Index", "Middle", "Ring"};
    
    // 分别测试每根手指
    for (int finger = 0; finger < 4; finger++) {
        ROS_INFO("=== Testing %s Finger (ID: %d) ===", finger_names[finger], finger);
        
        const auto& sequence = finger_test_sequences[finger];
        
        for (size_t i = 0; i < sequence.size(); i++) {
            const auto& cmd = sequence[i];
            std_msgs::UInt8MultiArray command;
            command.data = cmd;
            
            // 解析持续时间
            uint16_t duration_ms = (cmd[3] << 8) | cmd[4];
            
            // 显示命令信息
            const char* freedom_type = (cmd[1] == 0) ? "Open/Close" : "Circular";
            ROS_INFO("Step %2zu: %s - %s %d%%, %dms", 
                     i + 1, finger_names[finger], freedom_type, cmd[2], duration_ms);
            
            command_pub.publish(command);
            
            // 等待时间 = 持续时间 + 安全余量
            uint16_t wait_time = duration_ms + 300;  // 300ms安全余量
            ros::Duration(wait_time / 1000.0).sleep();
        }
        
        ROS_INFO("=== %s Finger Test Completed ===", finger_names[finger]);
        
        // 在手指之间添加延迟
        if (finger < 3) {
            ROS_INFO("Waiting before next finger test...");
            ros::Duration(2.0).sleep();
        }
    }
    
    ROS_INFO("=== Starting Coordinated Hand Test ===");
    
    // 协调测试 - 所有手指同时运动
    std::vector<std::vector<uint8_t>> coordinated_tests = {
        // 所有手指同时张开
        {0, 0, 0,   0x01, 0xF4},   // 大拇指，500ms
        {1, 0, 0,   0x01, 0xF4},   // 食指，500ms
        {2, 0, 0,   0x01, 0xF4},   // 中指，500ms
        {3, 0, 0,   0x01, 0xF4},   // 无名指，500ms
        
        // 所有手指同时闭合
        {0, 0, 100, 0x01, 0xF4},
        {1, 0, 100, 0x01, 0xF4},
        {2, 0, 100, 0x01, 0xF4},
        {3, 0, 100, 0x01, 0xF4},
        
        // 波浪式闭合
        {0, 0, 100, 0x00, 0x64},   // 大拇指，100ms
        {1, 0, 100, 0x00, 0x64},   // 食指，100ms
        {2, 0, 100, 0x00, 0x64},   // 中指，100ms
        {3, 0, 100, 0x00, 0x64},   // 无名指，100ms
        
        // 波浪式张开
        {0, 0, 0,   0x00, 0x64},
        {1, 0, 0,   0x00, 0x64},
        {2, 0, 0,   0x00, 0x64},
        {3, 0, 0,   0x00, 0x64}
    };
    
    for (const auto& cmd : coordinated_tests) {
        std_msgs::UInt8MultiArray command;
        command.data = cmd;
        
        uint16_t duration_ms = (cmd[3] << 8) | cmd[4];
        const char* finger_name = finger_names[cmd[0]];
        
        ROS_INFO("Coordinated: %s - %s %d%%, %dms", 
                 finger_name, (cmd[1] == 0 ? "Open/Close" : "Circular"), cmd[2], duration_ms);
        
        command_pub.publish(command);
        ros::Duration(duration_ms / 1000.0).sleep();
    }
    
    ROS_INFO("=== Sending Final Homing Commands ===");
    
    // 最终归位 - 所有手指回到初始位置
    std::vector<std::vector<uint8_t>> final_homing = {
        {0, 0, 0, 0x01, 0xF4},    // 500ms
        {1, 0, 0, 0x01, 0xF4},
        {2, 0, 0, 0x01, 0xF4},
        {3, 0, 0, 0x01, 0xF4}
    };
    
    for (const auto& cmd : final_homing) {
        std_msgs::UInt8MultiArray command;
        command.data = cmd;
        command_pub.publish(command);
    }
    
    ROS_INFO("All test sequences completed successfully!");
    ROS_INFO("Hand is in home position.");
    
    return 0;
}