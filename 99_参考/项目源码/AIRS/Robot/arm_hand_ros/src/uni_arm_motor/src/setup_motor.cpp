#include <ros/ros.h>

#include <locale>
#include <thread>

#include "taihu_motor/SetNewId.h"
#include "taihu_motor/SetZeroPosition.h"
#include "taihu_motor/taihu_motor.h"

bool set_new_id(taihu_motor::SetNewId::Request& req,
                taihu_motor::SetNewId::Response& res) {
    ROS_INFO("%s(): can_if=%s, motor_id=%d, new_id=%d", __func__,
             req.can_if.c_str(), req.motor_id, req.new_id);
    // Create bus
    std::shared_ptr<CanBus> bus;
    try {
        bus = std::make_shared<CanBus>(req.can_if);
    } catch (std::exception const& ex) {
        res.result = false;
        res.description = "Failed to create can bus:" + req.can_if;
        return true;
    }

    auto motor =
        std::make_shared<taihu_motor::taihuMotor>(bus, req.motor_id, 1);
    bool ret = motor->connect();
    if (!ret) {
        res.result = false;
        res.description =
            "Failed to connect motor:" + std::to_string(req.motor_id) +
            " on can bus:" + req.can_if;
        return true;
    }
    // Set new id to motor
    ret = motor->set_new_id(req.new_id);
    if (!ret) {
        res.result = false;
        res.description =
            "Failed to set new id to motor:" + std::to_string(req.motor_id) +
            " on can bus:" + req.can_if;
        return true;
    }

    res.result = true;
    res.description = "Success";
    return true;
}

bool set_zero_position(taihu_motor::SetZeroPosition::Request& req,
                       taihu_motor::SetZeroPosition::Response& res) {
    ROS_INFO("%s(): can_if=%s, motor_id=%d", __func__, req.can_if.c_str(),
             req.motor_id);
    // Create bus
    std::shared_ptr<CanBus> bus;
    try {
        bus = std::make_shared<CanBus>(req.can_if);
    } catch (std::exception const& ex) {
        res.result = false;
        res.description = "Failed to create can bus:" + req.can_if;
        return true;
    }
    // Create motor & connect it
    auto motor =
        std::make_shared<taihu_motor::taihuMotor>(bus, req.motor_id, 1);
    bool ret = motor->connect();
    if (!ret) {
        res.result = false;
        res.description =
            "Failed to connect motor:" + std::to_string(req.motor_id) +
            " on can bus:" + req.can_if;
        return true;
    }
    // Set current position as zero position to motor
    ret = motor->set_zero_position();
    if (!ret) {
        res.result = false;
        res.description = "Failed to set zero position to motor:" +
                          std::to_string(req.motor_id) +
                          " on can bus:" + req.can_if;
        return true;
    }
    res.result = true;
    res.description = "success";
    return true;
}

int main(int argc, char** argv) {
    setlocale(LC_ALL, "");
    ros::init(argc, argv, "taihu_motor_setting");
    ros::NodeHandle nh;

    ros::ServiceServer service1 =
        nh.advertiseService("/taihu_motor/set_new_id", set_new_id);
    ros::ServiceServer service2 = nh.advertiseService(
        "/taihu_motor/set_zero_position", set_zero_position);
    ROS_WARN(
        "Caution: Make sure the motor is powered on again before setting up.");
    ros::spin();

    return 0;
}
