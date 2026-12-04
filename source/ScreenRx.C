#include "include\includes.h"

volatile uchar aim_key_val = 0;
volatile uchar screen_clock_bcd[6];
static uchar rx_frame[13];
static uchar rx_used = 0;
static uchar rx_size = 0;

/* Length based DGUS frames. A payload byte 0x5A is data, not a new header.
 * Only accepted complete frames reach the application's event mailbox.
 */
void ScreenRxByte(uchar value)
{
    uchar i;
    uint vp;
    uint word_value;
    if (rx_used == 0)
    {
        if (value == 0x5A) rx_frame[rx_used++] = value;
        return;
    }
    if (rx_used == 1)
    {
        if (value == 0xA5) rx_frame[rx_used++] = value;
        else if (value != 0x5A) rx_used = 0;
        return;
    }
    if (rx_used == 2)
    {
        if (value != 6 && value != 10)
        {
            rx_used = 0;
            return;
        }
        rx_size = value + 3;
    }
    rx_frame[rx_used++] = value;
    if (rx_used < rx_size) return;
    rx_used = 0;
    if (rx_size == 13 && rx_frame[3] == 0x81 &&
        rx_frame[4] == 0x20 && rx_frame[5] == 0x07)
    {
        screen_clock_bcd[0] = rx_frame[6]; screen_clock_bcd[1] = rx_frame[7];
        screen_clock_bcd[2] = rx_frame[8]; screen_clock_bcd[3] = rx_frame[10];
        screen_clock_bcd[4] = rx_frame[11]; screen_clock_bcd[5] = rx_frame[12];
        real_time_flag = 1;
        return;
    }
    if (rx_size != 9 || rx_frame[3] != 0x83 || rx_frame[6] != 1) return;
    vp = ((uint)rx_frame[4] << 8) | rx_frame[5];
    word_value = ((uint)rx_frame[7] << 8) | rx_frame[8];
    if (!normal_flow_active && vp >= 0x10E0 && vp <= 0x10E6)
    {
        /* Native DGUS continuous 0/1 increments are repeat events. Screen
         * values are not the engineering parameters themselves.
         */
        if (rinterrupt == rinterrupt_Yes) return;
        switch ((uchar)(vp - 0x10E0))
        {
            case 0: key_val = 0x73; break;
            case 1: key_val = 0x74; break;
            case 2: key_val = 0x75; break;
            case 3: key_val = 0x76; break;
            case 4: key_val = 0x7A; break;
            case 5: key_val = 0x80; break;
            default: key_val = 0x84; break;
        }
        rbuf[8] = key_val; rinterrupt = rinterrupt_Yes;
        return;
    }
    if ((vp == UI_KEY || (!normal_flow_active && vp == 0x0050)) && rx_frame[7] == 0)
    {
        if (normal_flow_active && rx_frame[8] == 0x0C) normal_stop_requested = 1;
        if (rinterrupt == rinterrupt_Yes && rx_frame[8] != 0x0C &&
            rx_frame[8] != 0x71 && rx_frame[8] != 0x81) return;
        key_val = rx_frame[8];
        /* Legacy menus still read rbuf[8]. Do not let numeric/RTC traffic
         * replace an already pending key. Key 0x0C always requests stop.
         */
        for (i = 0; i < 9; i++) rbuf[i] = rx_frame[i];
        rinterrupt = rinterrupt_Yes;
    }
    else if (vp == UI_AIM_KEY && rx_frame[7] == 0)
    {
        aim_key_val = rx_frame[8];
        rinterrupt_ld = rinterrupt_Yes;
    }
    else if ((vp >= 0x1080 && vp <= 0x1088) || (vp >= 0x10A0 && vp <= 0x10A5))
    {
        if (!normal_flow_active) ProductEditWord(vp, word_value);
    }
    else if ((vp >= 0x1040 && vp <= 0x1045) || vp == 0x104B)
    {
        if (!normal_flow_active) ProductEditWord(vp, word_value);
    }
}
