#ifndef __SEMOTOR_H
#define __SEMOTOR_H

#include <memory> 
#include <string> 
// #include <unordered_map> //哈希表容器（虽然这里没用到）
// #include <algorithm> //std::clamp 等算法

#include "can_bus.h"  
#include "semotor_rw_api.h"

namespace semotor
{

class SEMOTOR
{
public:
SEMOTOR(std::shared_ptr<CanBus> bus, uint32_t motor_id) : bus_{ bus }, motor_id_{ motor_id }
{
    connected_ = false;
}
~SEMOTOR(void)
{
}

bool connect()
{
    connected_ = (float2bag(0.0f, 0, MOTOR_WR_Major, motor_id_) == 0) ? false : true;
    return connected_;
}

///[251029]
float set_mode(int mode_)
{
    return float2bag((float)mode_, 1, MOTOR_WR_CONTROL_MODE, motor_id_);
}

bool enable()
{
    struct can_frame cmd_frame = { 0 }, resp_frame = { 0 }; //命令帧cmd_frame，响应帧 resp_frame
    uint8_t temp[8] = {0x80,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFC}; //特殊指令

    cmd_frame.can_id = motor_id_;
    cmd_frame.can_dlc = 8;
    memcpy(cmd_frame.data, temp, 8);
    try
    {
        if (!bus_->send_recv(&cmd_frame, &resp_frame)) //发送并接收成功才返回true
        {
        std::cout << "enable failed" << std::endl;
        return 0;
        }
        return 1;
    }
    catch (...)
    {
    return 0;
    }
}

float get_position()
{
    ///[251029]return(float2bag(0.0f, 0, MOTOR_OR_angle, motor_id_));
    float position = float2bag(0.0f, 0, MOTOR_OR_angle, motor_id_);
    ///[251029]std::cout << "position = " << position << std::endl; 
    return position;
}

float get_velocity()
{
    ///[251029]return(float2bag(0.0f, 0, MOTOR_OR_velocity, motor_id_));
    float vel = float2bag(0.0f, 0, MOTOR_OR_velocity, motor_id_);
    ///[251029]std::cout << "speed = " << vel << std::endl; 
    return vel;
}

float get_torque()
{
    return(float2bag(0.0f, 0, MOTOR_OR_torque, motor_id_));
}

////////////////////////////用户使用函数//////////////////////////////////////
/** 读写电机参数 
 *  @param parameter   设置的参数值，读时设置为0
 *  @param RW          读写：置0读，置1写
 *  @param type        参数类型，头文件中定义如：MOTOR_OR_temperature 读取电机温度
 *  @param id          电机的ID号
 *  @note
 */ 
float float2bag(float parameter,uint8_t RW,uint8_t type,uint8_t id){
    struct can_frame cmd_frame = { 0 }, resp_frame = { 0 }; 

    unsigned char *pdata = (unsigned char *)&parameter;
    uint8_t temp[8] = {0x80,*pdata++,*pdata++,*pdata++,*pdata++,RW,type,0xEC};//小端模式

    cmd_frame.can_id = id;
    cmd_frame.can_dlc = 8;
    memcpy(cmd_frame.data, temp, 8);

    try
    {
        if (!bus_->send_recv(&cmd_frame, &resp_frame)) //发送并接收成功才返回true
        {
        std::cout << "send_recv failed" << std::endl;

        return 0;
        }

        //bus_->send_recv(&cmd_frame, &resp_frame);
        return(unpack_cmd(resp_frame.data));
        // // 检查响应是否来自目标电机
        // bool ack    = resp_frame.data[0] & 0x80; // bit7
        // bool fault  = resp_frame.data[0] & 0x40; // bit6
        // bool enable = resp_frame.data[0] & 0x10; // bit4
        // uint8_t dev_id = resp_frame.data[0] & 0x0F; // bit3-0

        // if (ack && (dev_id == id) && (resp_frame.data[5] == type))
        // {
        //     return 1; // 成功
        // }
        // else
        // {
        //     std::cerr << "Invalid response" << std::endl;
        //     return 0; // 响应无效
        // }
    }
    catch (...)
    {
    return 0;
    }
}

//控制指令：
//设置PD参数,参数对应关系看motorConsole上位机,例如速度控制p1:期望速度 p2:速度环kp p3:无设置 p4:无设置 p5:速度环ki,model为电机模式,id为电机id
/** 控制指令： 
 *  @param p1~p5       对应相应的发送参数
 *  @param id          电机的ID号
 *  @note 必须确保电机处于正确的控制模式，如：float2bag(IMPEDANCE,1,MOTOR_WR_CONTROL_MODE,id);切换到阻抗控制
 *        函数中的temp为CAN的8个数据帧
 */  
float set_motor_para_bt(float p1,float p2,float p3,float p4,float p5,int model,int id){
    struct can_frame cmd_frame = { 0 }, resp_frame = { 0 }; //命令帧cmd_frame，响应帧 resp_frame

    uint8_t temp[8];
    if(model == IMPEDANCE){                                            //阻抗控制模式
        uint16_t p_int = float_to_uint(p1, P_MIN, P_MAX, 15);          //期望角度   单位：弧度
        uint16_t v_int = float_to_uint(p2, V_MIN, V_MAX, 12);          //期望角速度 单位：弧度每秒
        uint16_t kp_int = float_to_uint(p3, KP_MIN, KP_MAX, 12);       //刚度系数
        uint16_t kd_int = float_to_uint(p4, KD_MIN, KD_MAX, 12);       //阻尼系数
        uint16_t t_int = float_to_uint(p5, T_MIN, T_MAX, 12);          //扭矩前馈   单位：牛米
        temp[0] = (uint8_t)(p_int >> 8 & 0x7f);
        temp[1] = (uint8_t)(p_int & 0xFF);
        temp[2] = (uint8_t)(v_int >> 4);
        temp[3] = (uint8_t)(((v_int & 0xF) << 4) | (kp_int >> 8));
        temp[4] = (uint8_t)(kp_int & 0xFF);
        temp[5] = (uint8_t)(kd_int >> 4);
        temp[6] = (uint8_t)(((kd_int & 0xF) << 4) | (t_int >> 8));
        temp[7] = (uint8_t)(t_int & 0xff);
    }
    else if(model == SPEED){                                           //速度控制模式
        uint32_t v_int = float_to_uint(p1, V_MIN, V_MAX, 31);          //期望角速度 单位：弧度每秒
        uint16_t kvp_int = float_to_uint(p2, KP_MIN, KP_MAX, 16);      //速度环Kp
        uint16_t kvi_int = float_to_uint(p5, KI_MIN, KI_MAX, 16);      //速度环Ki
        temp[0] = (uint8_t)(v_int >> 24 & 0x7f);
        temp[1] = (uint8_t)(v_int >> 16 & 0xFF);
        temp[2] = (uint8_t)(v_int >> 8 & 0xFF);
        temp[3] = (uint8_t)(v_int & 0xFF);
        temp[4] = (uint8_t)(kvp_int >> 8 & 0xFF);
        temp[5] = (uint8_t)(kvp_int & 0xff);
        temp[6] = (uint8_t)(kvi_int >> 8 & 0xFF);
        temp[7] = (uint8_t)(kvi_int & 0xff);
    }
    else if(model == POSITION){                                         //位置控制模式
        uint16_t p_int = float_to_uint(p1, P_MIN, P_MAX, 15); 
        uint16_t kvp_int = float_to_uint(p2, KP_MIN, KP_MAX, 12);       //位置环Kp
        uint16_t kp_int = float_to_uint(p3, KP_MIN, KP_MAX, 12);        //速度环Kp
        uint16_t kd_int = float_to_uint(p4, KD_MIN, KD_MAX, 12);        //位置环Kd
        uint16_t kvi_int = float_to_uint(p5, KI_MIN, KI_MAX, 12);       //速度环Ki
        temp[0] = (uint8_t)(p_int >> 8 & 0x7f);
        temp[1] = (uint8_t)(p_int & 0xFF);
        temp[2] = (uint8_t)(kvp_int >> 4);
        temp[3] = (uint8_t)(((kvp_int & 0xF) << 4) | (kp_int >> 8));
        temp[4] = (uint8_t)(kp_int & 0xFF);
        temp[5] = (uint8_t)(kd_int >> 4);
        temp[6] = (uint8_t)(((kd_int & 0xF) << 4) | (kvi_int >> 8));
        temp[7] = (uint8_t)(kvi_int & 0xff);
    }
    
    // TxMes.StdId = id;//设置CAN的ID帧，修改为自己程序中的CAN数据结构体
    // canTrans(temp); //使用CAN发送数据包，修改为自己程序中的CAN发送函数
    // 设置命令帧 ID 和数据
    cmd_frame.can_id = id;
    cmd_frame.can_dlc = 8;
    memcpy(cmd_frame.data, temp, 8);
    try
    {
        if (!bus_->send_recv(&cmd_frame, &resp_frame)) //发送并接收成功才返回true
        {
        std::cout << "send_recv failed" << std::endl;
        return 0;
        }
        //bus_->send_recv(&cmd_frame, &resp_frame);
        return(unpack_cmd(resp_frame.data));
    }
    catch (...)
    {
    return 0;
    }
}


/** //CAN数据解包 
 */  
float unpack_cmd(uint8_t *data) 
{
    ///[251029]
    ///[251029]std::cout << "data[0] = 0x" << std::hex << std::uppercase << static_cast<int>(data[0]) << std::dec << std::endl;
    ///[251029]std::cout << "data[1] = 0x" << std::hex << std::uppercase << static_cast<int>(data[1]) << std::dec << std::endl;
    ///[251029]std::cout << "data[2] = 0x" << std::hex << std::uppercase << static_cast<int>(data[2]) << std::dec << std::endl;
    ///[251029]std::cout << "data[3] = 0x" << std::hex << std::uppercase << static_cast<int>(data[3]) << std::dec << std::endl;
    ///[251029]std::cout << "data[4] = 0x" << std::hex << std::uppercase << static_cast<int>(data[4]) << std::dec << std::endl;
    ///[251029]std::cout << "data[5] = 0x" << std::hex << std::uppercase << static_cast<int>(data[5]) << std::dec << std::endl;
	if((data[0]&0x80) && data[5]&0x7f){	//float2bag读写参数后，电机返回数据包解包
		uint8_t type = data[5]; //电机返回的是哪个参数
		unionFloat canRecev;
		canRecev.uValue[0] = data[1]; //canRecev.fValue中为返回的对应参数的值
		canRecev.uValue[1] = data[2];
		canRecev.uValue[2] = data[3];
		canRecev.uValue[3] = data[4];
        // std::cout << "canRecev.uValue: ["
        //           << static_cast<int>(canRecev.uValue[0]) << ", "
        //           << static_cast<int>(canRecev.uValue[1]) << ", "
        //           << static_cast<int>(canRecev.uValue[2]) << ", "
        //           << static_cast<int>(canRecev.uValue[3]) << "]"
        //           << std::endl;
        // std::cout << canRecev.fValue << std::endl;
        return canRecev.fValue;
		// uint8_t temp[13];
		// sprintf(temp,"d:%.2f,t:%d",canRecev.fValue,type); // float 到 char
		// HAL_UART_Transmit(&huart1,(uint8_t *)temp,12,1000);

	}
	else{	//set_motor_para_bt设置参数后，电机返回数据包解包
		uint16_t id = data[0] & 0x0f;                                    //接收到的id
		uint16_t p_int = (data[1]<<8)|data[2];                           //常见的 MIT Cheetah 电机风格协议，把位置（16 位）、速度（12 位）、电流/力矩（12 位）打包在几字节里
		uint16_t v_int = (data[3]<<4)|(data[4]>>4); 
		uint16_t i_int = ((data[4]&0xF)<<8)|data[5]; 
		/// convert uints to floats /// 
		float p = uint_to_float(p_int, P_MIN, P_MAX, 16);                //返回的电机角度
		float v = uint_to_float(v_int, V_MIN, V_MAX, 12);                //返回的电机角速度 
		float t = uint_to_float(i_int, -T_MAX, T_MAX, 12);               //返回的电机扭矩 
        return p;
	}
}


////////////////////////////用户使用函数//////////////////////////////////////

/////////////////////////////底层函数////////////////////////////////
float uint_to_float(int x_int, float x_min, float x_max, int bits) {
     /// converts unsigned int to float, given range and number of bits /// 
     float span = x_max - x_min; float offset = x_min; 
     return ((float)x_int)*span/((float)((1<<bits)-1)) + offset; 
} 

//float转uint
unsigned int float_to_uint(float x, float x_min, float x_max, int bits){
    /// Converts a float to an unsigned int, given range and number of bits ///
    float span = x_max - x_min;
    float offset = x_min;
    return ((x-offset)*(float)((unsigned int)(1<<bits)-1)/span);
}

private:
  std::shared_ptr<CanBus> bus_;
  uint32_t motor_id_;
  bool connected_;

};



};  // namespace semotor

#endif  // __SEMOTOR_H