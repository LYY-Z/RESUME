#include <locale>
#include <ros/ros.h>

#include "chassis.h"

int main(int argc, char **argv)
{
    
    setlocale(LC_ALL, "");
    ros::init(argc, argv, "chassis_and_waist_node");

    
    ros::NodeHandle nh, nh_private{"~"}; 
    ros::AsyncSpinner spinner{2}; 
    spinner.start();

    semotor::Chassis chassis{nh, nh_private}; 
    chassis.run(); 

    return 0;
}
