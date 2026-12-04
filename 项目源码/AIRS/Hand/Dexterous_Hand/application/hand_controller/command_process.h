#ifndef __COMMAND_PROCESS_H
#define __COMMAND_PROCESS_H

#include "can.h"

void Process_ROS_Command(ROS_CommandTypeDef *command);
void Process_All_Commands(void);

#endif
