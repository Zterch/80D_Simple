#include "include\includes.h"

sbit DQ = P3^7;

int ds18_temperature10 = 0;
volatile uchar ds18_thermal_state = 3; /* 0 normal, 1 <=5 C, 2 >35 C, 3 invalid */
bit ds18_valid = 0;
volatile bit ds18_bus_busy = 0;
volatile uchar ds18_age_ticks = 255;
uchar ds18_error = 1;
static uchar ds18_state;
static uchar ds18_stamp;
static uchar xdata scratchpad[9];

/* Timer4 is unused by this product's UARTs/motor-free control path.
 * SYSCLK/12 = 1.8432 MHz, zero auto-reload. Hardware timing avoids the old
 * compiler-dependent loops; no Timer0/2 pulse registers are borrowed.
 */
static uint BusTicks(void)
{
    uchar high_byte, low_byte;
    do
    {
        high_byte = TH4;
        low_byte = TL4;
    } while (high_byte != TH4);
    return ((uint)high_byte << 8) | low_byte;
}

static void WaitTicks(uint ticks)
{
    uint start = BusTicks();
    while ((uint)(BusTicks() - start) < ticks);
}

static void TimerInit(void)
{
    EIE2 &= ~0x04; /* No Timer4 interrupt. UART1 uses Timer1, not Timer4. */
    T4CON = 0;
    CKCON &= ~0x40;
    RCAP4H = 0; RCAP4L = 0; TH4 = 0; TL4 = 0;
    T4CON = 0x04;
}

void DS18B20_GPIO_Init(void)
{
    P3MDOUT &= ~0x80;
    DQ = 1;
    ds18_temperature10 = 0;
    ds18_thermal_state = 3;
    ds18_valid = 0;
    ds18_bus_busy = 0;
    ds18_age_ticks = 255;
    ds18_error = 1;
    ds18_state = 0;
    ds18_stamp = open_loop_10ms_tick - 20;
}

uchar DS18B20_Reset(void)
{
    uchar start;
    bit saved_ea, absent;
    DQ = 1;
    WaitTicks(20);
    if (!DQ) return 1;
    DQ = 0;
    WaitTicks(940); /* >=480 us low; interrupts remain enabled. */
    saved_ea = EA;
    EA = 0;
    start = TL4;
    DQ = 1;
    while ((uchar)(TL4 - start) < 130);
    absent = DQ;
    EA = saved_ea;
    WaitTicks(800); /* high recovery totals >=480 us */
    return absent || !DQ;
}

static uchar ReadBit(void)
{
    uchar start;
    bit saved_ea, value;
    saved_ea = EA;
    EA = 0;
    start = TL4;
    DQ = 0;
    while ((uchar)(TL4 - start) < 5);
    DQ = 1;
    while ((uchar)(TL4 - start) < 20);
    value = DQ;
    EA = saved_ea;
    while ((uchar)(TL4 - start) < 130);
    return value;
}

void DS18B20_WriteByte(uchar value)
{
    uchar i, start;
    bit saved_ea;
    for (i = 0; i < 8; i++)
    {
        saved_ea = EA;
        EA = 0;
        start = TL4;
        DQ = 0;
        if (value & 1)
        {
            while ((uchar)(TL4 - start) < 5);
        }
        else
        {
            while ((uchar)(TL4 - start) < 120);
        }
        DQ = 1;
        EA = saved_ea;
        while ((uchar)(TL4 - start) < 130);
        value >>= 1;
    }
}

uchar DS18B20_ReadByte(void)
{
    uchar i, value = 0;
    for (i = 0; i < 8; i++)
    {
        value >>= 1;
        if (ReadBit()) value |= 0x80;
    }
    return value;
}

static uchar ScratchCrc(void)
{
    uchar i, j, value, crc = 0;
    for (i = 0; i < 8; i++)
    {
        value = scratchpad[i];
        for (j = 0; j < 8; j++)
        {
            if ((crc ^ value) & 1) crc = (crc >> 1) ^ 0x8C;
            else crc >>= 1;
            value >>= 1;
        }
    }
    return crc;
}

static void DecodeScratchpad(void)
{
    int raw;
    uint unsigned_raw;
    uchar resolution;
    if (ScratchCrc() != scratchpad[8] || scratchpad[5] != 0xFF ||
        scratchpad[6] != 0x0C || scratchpad[7] != 0x10 ||
        (scratchpad[4] & 0x9F) != 0x1F)
    {
        ds18_error = 2;
        ds18_valid = 0;
        return;
    }
    unsigned_raw = ((uint)scratchpad[1] << 8) | scratchpad[0];
    resolution = (scratchpad[4] >> 5) & 3;
    if (resolution == 0) unsigned_raw &= 0xFFF8;
    else if (resolution == 1) unsigned_raw &= 0xFFFC;
    else if (resolution == 2) unsigned_raw &= 0xFFFE;
    raw = (int)unsigned_raw;
    if (raw < -880 || raw > 2000)
    {
        ds18_error = 2;
        ds18_valid = 0;
        return;
    }
    /* Signed 0.1 C, rounded to nearest tenth. */
    ds18_temperature10 = raw < 0 ? -((-raw * 10 + 8) / 16) : (raw * 10 + 8) / 16;
    /* Publish one atomic byte for interrupt-side protection. C51 functions
     * share local storage unless reentrant: never copy the 16-bit reading
     * through a shared helper used by foreground and both pulse interrupts.
     */
    ds18_thermal_state = ds18_temperature10 <= 50 ? 1 : (ds18_temperature10 > 350 ? 2 : 0);
    temperature_HJ = ds18_temperature10 < 0 ? 0 : (uint)ds18_temperature10;
    ds18_error = 0;
    ds18_age_ticks = 0;
    ds18_valid = 1;
}

static bit ReserveBus(void)
{
    bit saved_et2;
    uint phase;
    uchar frequency;
    saved_et2 = ET2;
    ET2 = 0;
    if (Pulse_time_flag)
    {
        ET2 = saved_et2;
        return 0;
    }
    phase = open_loop_phase;
    frequency = open_loop_frequency;
    if (open_loop_scheduler_active &&
        (!frequency || phase >= 10017 || (10017 - phase) / frequency < 100))
    {
        ET2 = saved_et2;
        return 0; /* Need >=10 ms before the next pair for bus traffic. */
    }
    ds18_bus_busy = 1;
    ET2 = saved_et2;
    return 1;
}

void DS18B20_Service(void)
{
    uchar i, elapsed;
    if (ds18_age_ticks >= 250) ds18_valid = 0;
    elapsed = (uchar)(open_loop_10ms_tick - ds18_stamp);
    if ((!ds18_state && elapsed < 20) || (ds18_state && elapsed < 80)) return;
    if (!ReserveBus()) return;
    TimerInit();
    if (!ds18_state)
    {
        if (DS18B20_Reset())
        {
            ds18_valid = 0;
            ds18_error = 1;
        }
        else
        {
            DS18B20_WriteByte(0xCC);
            DS18B20_WriteByte(0x44);
            ds18_state = 1;
        }
        ds18_stamp = open_loop_10ms_tick;
    }
    else
    {
        if (!ReadBit())
        {
            ds18_valid = 0;
            ds18_error = 3;
        }
        else if (DS18B20_Reset())
        {
            ds18_valid = 0;
            ds18_error = 1;
        }
        else
        {
            DS18B20_WriteByte(0xCC);
            DS18B20_WriteByte(0xBE);
            for (i = 0; i < 9; i++) scratchpad[i] = DS18B20_ReadByte();
            DecodeScratchpad();
        }
        ds18_state = 0;
        ds18_stamp = open_loop_10ms_tick;
    }
    DQ = 1;
    ds18_bus_busy = 0;
}

void Read_DS18B20_Temp(void)
{
    DS18B20_Service();
}
