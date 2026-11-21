#include "include\includes.h"

/* Calibrated from the disconnected board: DAC code 1024 gives CVOL 2400 mV.
 * Supply protocol: 0..800 V is commanded by 0..4600 mV.
 * Round down the maximum DAC code; the zener is not the voltage scaling element.
 */
#define CVOL_CAL_DAC_CODE 1024UL
#define CVOL_CAL_MV       2400UL
#define CVOL_MAX_MV       4600UL
#define CVOL_MAX_DAC_CODE (CVOL_MAX_MV * CVOL_CAL_DAC_CODE / CVOL_CAL_MV)

static uint SupplyVoltageToDAC(uint voltage)
{
    if (voltage > 800) voltage = 800;
    return (uint)((ulong)voltage * CVOL_MAX_DAC_CODE / 800UL);
}

void fnDischangVolt_OutPut_uiA(uint voltage)
{
    uint dac_value;
    dac_value = SupplyVoltageToDAC(voltage);
    DAC0L = (uchar)dac_value;
    DAC0H = (uchar)(dac_value >> 8);
}

void fnDischangVolt_OutPut_uiB(uint voltage)
{
    uint dac_value;
    dac_value = SupplyVoltageToDAC(voltage);
    DAC1L = (uchar)dac_value;
    DAC1H = (uchar)(dac_value >> 8);
}

void DAC0_Init(void)
{
   REF0CN |= 0x03;                  // 启用内部的电压基准源
   DAC0CN  = 0x80;                  // 启用 DAC0 更新数据高位时更新输出 格式为最高4位无效
   DAC1CN  = 0x80;                  // 启用 DAC1 更新数据高位时更新输出 格式为最高4位无效
}












