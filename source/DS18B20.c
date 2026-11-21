#include "include/DS18B20.H"

// 如果你的硬件已经接了上拉电阻，这里直接复用 P3.7
sbit DQ = P3^7; 

void DS18B20_DelayUs(uint us)
{
    while(us--)
    {
        _nop_(); _nop_(); _nop_(); _nop_(); _nop_(); 
    }
}

void DS18B20_DelayMs(uint ms)
{
    uint i, j;
    for(i = 0; i < ms; i++)
        for(j = 0; j < 1000; j++); 
}

void DS18B20_GPIO_Init(void)
{
    P3MDOUT &= ~0x80; // P3.7 配置为开漏
    DQ = 1; 
}

uchar DS18B20_Reset(void) // 修改：uint8_t 改 uchar
{
    uchar presence;       // 修改：uint8_t 改 uchar
    EA = 0; 

    DQ = 0; 
    DS18B20_DelayUs(480); 
    DQ = 1; 
    DS18B20_DelayUs(60); 
    
    presence = DQ; 
    
    DS18B20_DelayUs(240); 

    EA = 1; 
    return presence; 
}

void DS18B20_WriteByte(uchar dat) // 修改：uint8_t 改 uchar
{
    uchar i; // 修改：uint8_t 改 uchar
    EA = 0; 
    for(i = 0; i < 8; i++)
    {
        DQ = 0;
        _nop_(); _nop_(); 
        if(dat & 0x01)
        {
            DQ = 1; 
            DS18B20_DelayUs(60); 
        }
        else
        {
            DS18B20_DelayUs(60); 
            DQ = 1; 
        }
        _nop_(); _nop_(); 
        dat >>= 1;
    }
    EA = 1; 
}

uchar DS18B20_ReadByte(void) // 修改：uint8_t 改 uchar
{
    uchar i, dat = 0; // 修改：uint8_t 改 uchar
    EA = 0; 
    for(i = 0; i < 8; i++)
    {
        DQ = 0;
        _nop_(); _nop_(); 
        DQ = 1;           
        _nop_(); _nop_(); 
        _nop_(); _nop_(); _nop_(); 
        dat >>= 1;
        if(DQ) {
            dat |= 0x80;  
        }
        DS18B20_DelayUs(60); 
    }
    EA = 1; 
    return dat;
}

void Read_DS18B20_Temp(void)
{
    uchar temp_lsb, temp_msb; // 修改：uint8_t 改 uchar
    int raw_temp;             // 修改：int16_t 改 int (C51中int就是16位)
    float actual_temp;

    if(DS18B20_Reset() != 0) 
    {
        temperature_HJ = 0; 
        return;
    }

    DS18B20_WriteByte(0xCC); 
    DS18B20_WriteByte(0x44); 

    DS18B20_DelayMs(750);    

    if(DS18B20_Reset() != 0) return; 

    DS18B20_WriteByte(0xCC); 
    DS18B20_WriteByte(0xBE); 

    temp_lsb = DS18B20_ReadByte(); 
    temp_msb = DS18B20_ReadByte(); 

    // 组合数据
    raw_temp = (int)(((uint)temp_msb << 8) | temp_lsb);
    
    actual_temp = (float)raw_temp * 0.0625;
    
    temperature_HJ = (uint)(actual_temp * 10); 
}