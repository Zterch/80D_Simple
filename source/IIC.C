
#include "include\includes.h"

/*用来读写AT24C512外设EEPROM 64KBytes大小*/


volatile bit    SM_BUSY = 0;             //SMB0忙标志位.
unsigned char   SMBMODE = 0;             //SMB0读写控制字CHIP_SELECT+R/W.
unsigned char   SMB_num = 0;             //SMB0一次读写的字节数..
unsigned int    start_adr = 0;           //SMB0读写字节在器件中的起始地址.
unsigned char   *SMB_Dat = 0;            //SMBUS中断传输数据指针

uchar  addr_num = 0;                     //两个字节地址计数
uchar  read_sign = 0;                    //选择读标志
uchar  chip_addr = 0;
uchar  read_flg = 0;
volatile uchar eeprom_err=0;


void init_smbus(void)
{
    SMB0CN    = 0x44;        //允许SMBUS, 应答返回AA(低电平有效)
    //SMB0CR    = 0xF0;        //配置传送速度,-(SYSCLK/2*SCL_BAUD);IIC总线速率寄存器SCL=100K  
    SMB0CR    = 116;  		   //	配置传送速度,SYSCLK/(2*(256-SMB0CR+2.5)) = 77.6K
    EIE1     |= 0x02;        //使能SMBUS中断
    EIP1     |= 0x02;        //设置SMBUS中断为高优先级
} 

/* Operation result survives until the next EEPROM request. */
volatile bit eeprom_last_ok = 1;

static bit WaitSmbus(void)
{
    uint guard = 0;
    uchar stamp = open_loop_10ms_tick;
    while (SM_BUSY)
    {
        if (++guard == 0 || (uchar)(open_loop_10ms_tick - stamp) >= 5)
        {
            STA = 0; STO = 1; SI = 0;
            SM_BUSY = 0; read_sign = 0; read_flg = 0;
            eeprom_err = 1;
            return 0;
        }
    }
    return 1;
}

static void WriteCycleWait(void)
{
    /* AT24C512 internal tWR <=5 ms. Two ~10 ms tick edges guarantee
     * at least one full tick after STOP, independent of foreground phase.
     * Delay fallback also covers callers with the tick interrupt disabled.
     */
    uchar stamp = open_loop_10ms_tick;
    uint guard = 0;
    while ((uchar)(open_loop_10ms_tick - stamp) < 2)
        if (++guard == 0) { Delay(1000); break; }
}

void write_data(unsigned char chip, unsigned int wordadr, uchar *dat, unsigned char number)
{
    eeprom_last_ok = 0;
    if (!WaitSmbus() || !number) return;
    eeprom_err = 0;
    read_sign = 0; read_flg = 0; addr_num = 0;
    SMB_num = number;
    SMBMODE = chip & 0xFE;
    start_adr = wordadr;
    SMB_Dat = dat;
    STO = 0; AA = 1; SI = 0;
    SM_BUSY = 1; STA = 1;
    if (!WaitSmbus()) return;
    if (eeprom_err) return;
    WriteCycleWait();
    eeprom_last_ok = 1;
}

void read_data(unsigned char chip, unsigned int wordadr, uchar *dat, unsigned char number)
{
    eeprom_last_ok = 0;
    if (!WaitSmbus() || !number) return;
    eeprom_err = 0;
    addr_num = 0;
    SMB_num = number;
    read_sign = 1; read_flg = 1;
    chip_addr = chip & 0xFE;
    SMBMODE = chip_addr; /* Random-read starts with device address + W. */
    start_adr = wordadr;
    SMB_Dat = dat;
    STO = 0; AA = 1; SI = 0;
    SM_BUSY = 1; STA = 1;
    if (!WaitSmbus()) return;
    if (eeprom_err) return;
    eeprom_last_ok = 1;
}

//SMBUS中断服务函数
void SMBUS_ISR(void) interrupt 7
{
    EA = 0;
    switch (SMB0STA)
    {
        case 0x08:
            SMB0DAT = SMBMODE;
            STA = 0;
            break;
        case 0x10:
            if (read_sign) SMB0DAT = chip_addr | 1;
            else SMB0DAT = SMBMODE;
            STA = 0;
            break;
        case 0x18:
            SMB0DAT = (uchar)(start_adr >> 8);
            addr_num = 2;
            break;
        case 0x28:
            if (read_sign)
            {
                if (read_flg == 1)
                {
                    read_flg = 2;
                    SMB0DAT = (uchar)start_adr;
                }
                else if (read_flg == 2)
                {
                    STO = 0;
                    STA = 1;
                }
            }
            else if (addr_num == 2)
            {
                addr_num = 0;
                SMB0DAT = (uchar)start_adr;
            }
            else if (SMB_num)
            {
                SMB0DAT = *SMB_Dat++;
                SMB_num--;
            }
            else
            {
                STO = 1;
                SM_BUSY = 0;
            }
            break;
        case 0x40:
            if (SMB_num == 1) AA = 0;
            break;
        case 0x50:
            if (SMB_num > 1)
            {
                *SMB_Dat++ = SMB0DAT;
                SMB_num--;
                AA = SMB_num > 1;
            }
            break;
        case 0x58:
            *SMB_Dat = SMB0DAT;
            STO = 1;
            SM_BUSY = 0;
            read_sign = 0;
            read_flg = 0;
            break;
        default:
            STO = 1;
            SM_BUSY = 0;
            read_sign = 0;
            read_flg = 0;
            eeprom_err = 1;
            break;
    }
    SI = 0;
    EA = 1;
}
