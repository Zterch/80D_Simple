#ifndef DS18B20_H
#define DS18B20_H

/* Single, externally powered DS18B20 on P3.7, with external DQ pull-up. */
extern int ds18_temperature10;
extern volatile uchar ds18_thermal_state;
extern bit ds18_valid;
extern volatile bit ds18_bus_busy;
extern volatile uchar ds18_age_ticks;
extern uchar ds18_error; /* 0 good, 1 no response, 2 CRC/data, 3 conversion busy */
void DS18B20_GPIO_Init(void);
void DS18B20_Service(void);
uchar DS18B20_Reset(void);
void DS18B20_WriteByte(uchar value);
uchar DS18B20_ReadByte(void);
void Read_DS18B20_Temp(void); /* Legacy entry now calls the nonblocking service. */

#endif
