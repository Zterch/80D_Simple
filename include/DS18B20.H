#ifndef __DS18B20_H__
#define __DS18B20_H__

#include "include\includes.h" // 包含你的工程主头文件

// 借用原来环境温度的变量
extern uint temperature_HJ; 

void DS18B20_GPIO_Init(void);
uchar DS18B20_Reset(void);        // 修改：uint8_t 改为 uchar
void DS18B20_WriteByte(uchar dat); // 修改：uint8_t 改为 uchar
uchar DS18B20_ReadByte(void);     // 修改：uint8_t 改为 uchar
void Read_DS18B20_Temp(void); 

#endif