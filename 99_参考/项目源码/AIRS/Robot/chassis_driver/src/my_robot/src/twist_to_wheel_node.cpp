#include <ros/ros.h>
#include <geometry_msgs/Twist.h>
#include <my_robot/semotorCommand.h>

class CmdVelAdapter
{
public:
    CmdVelAdapter(ros::NodeHandle& nh)
    {

        // 订阅全局运动控制指令
        cmd_vel_sub_ = nh.subscribe("/cmd_vel", 10, &CmdVelAdapter::cmdVelCallback, this);

        // 发布到你的电机控制话题
        chassis_cmd_pub_ = nh.advertise<my_robot::semotorCommand>("/chassis_cmd_topic", 10);

    }

private:
    ros::Subscriber cmd_vel_sub_;
    ros::Publisher chassis_cmd_pub_;

    void cmdVelCallback(const geometry_msgs::Twist::ConstPtr& msg)
    {
        //int motor_ids[3] = {1, 2, 3};

        // for (int i = 0; i < 3; ++i)
        // {
            my_robot::semotorCommand cmd;

            // 需要根据底盘运动学，把 机器人全局运动，转换成3个电机的指令
            cmd.p_des = {msg->linear.x, msg->linear.x, msg->linear.x};
            cmd.v_des = {0.0, 0.0, 0.0};  
            cmd.p_kp  = {10.0, 10.0, 10.0};
            cmd.p_kd  = {3.0, 3.0, 3.0};
            cmd.v_kp  = {0.0, 0.0, 0.0};   
            cmd.v_ki  = {0.0, 0.0, 0.0}; 
            cmd.t_ff  = {0.0, 0.0, 0.0}; 
            //cmd.mode  = {0, 0, 0};     
            cmd.id    = {1, 2, 3};//chassis motor id: 1：front motor/2：left rear motor/3：right rear motor

            chassis_cmd_pub_.publish(cmd);

            ROS_INFO("vel_cmd_published!!!");
            
            //ros::Duration(1.0).sleep();
        // }
    }
};

int main(int argc, char** argv)
{
    ros::init(argc, argv, "twist_to_wheel_node");
    ros::NodeHandle nh;

    CmdVelAdapter adapter(nh);

    ros::spin();
    return 0;
}
