#!/usr/bin/env python3
import rospy
from geometry_msgs.msg import Twist

def main():
    rospy.init_node("cmd_vel_toggle")
    pub = rospy.Publisher("/cmd_vel", Twist, queue_size=10)

    rate = rospy.Rate(1)  # 100 Hz

    toggle = True
    while not rospy.is_shutdown():
        msg = Twist()
        if toggle:
            msg.linear.x = 1.0
        else:
            msg.linear.x = 0.0

        #msg.angular.z = 0.5   # 保持不变
        pub.publish(msg)

        rospy.loginfo("Published linear.x=%.1f angular.z=%.1f",
                      msg.linear.x, msg.angular.z)

        toggle = not toggle
        rate.sleep()

if __name__ == "__main__":
    main()
