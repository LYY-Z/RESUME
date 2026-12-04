#include <ros/ros.h>

#include <locale>

#include "taihu_motor/dual_forearm.h"

int main(int argc, char **argv) {
    setlocale(LC_ALL, "");
    ros::init(argc, argv, "taihu_motor_node");
    ros::NodeHandle nh, nh_private("~");
    ros::AsyncSpinner spinner(2);
    spinner.start();

    taihu_motor::DualForearm dual_forearm(nh, nh_private);
    dual_forearm.run();

    return 0;
}
