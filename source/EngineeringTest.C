#include "include\includes.h"

/* Manual voltage is confined to engineering page 3. Normal user operation
 * uses its selected curve and mode-specific pulse profiles.
 */
uint engineering_test_voltage = 0;
volatile bit engineering_voltage_pending = 0;
static uint single_test_width;

void EngineeringNormalizePulses(void)
{
    uint requested = VP_PulseW;
    uchar maximum = 99;
    /* All engineering pulse fields use independent 50 us grids.
     * Pulse_jiange is first-rise to second-rise spacing. Invalid overlapping
     * combinations remain editable but cannot enter Ready or emit pulses.
     */
    ValidateVPParams();
    if (requested < 50) requested = 50;
    if (requested > 4950) requested = 4950;
    Pulse_time = (requested + 25) / 50;
    if (Pulse_time < 1) Pulse_time = 1;
    if (Pulse_time > maximum) Pulse_time = maximum;
    if (Pulse_time2 < 1) Pulse_time2 = 1;
    if (Pulse_time2 > 59) Pulse_time2 = 59;
    if (Pulse_jiange < 1) Pulse_jiange = 1;
    if (Pulse_jiange > 60) Pulse_jiange = 60;
    VP_PulseW = (uint)Pulse_time * 50;
}

void EngineeringBeginTest(void)
{
    OpenLoopStopPulses();
    OpenLoopSimmerOff();
    engineering_voltage_pending = 0;
    double_pluse_flag = 0;
    single_test_width = VP_PulseW;
    SetFrequency = single_curve_frequency;
    EngineeringNormalizePulses();
    /* Start on the 5 V grid so both directions keep the same fixed step. */
    engineering_test_voltage = ((CalcVPVoltage() + 2) / 5) * 5;
    VP_Volt = engineering_test_voltage;
}

void EngineeringSelectPulseMode(void)
{
    /* Standby only: seed each test mode from its own calibration page. */
    if (!double_pluse_flag)
    {
        single_test_width = VP_PulseW;
        double_pluse_flag = 1;
        VP_PulseW = double_curve[1];
        SetFrequency = double_curve_frequency;
        Pulse_time2 = (uchar)(double_curve[6] / 50);
        Pulse_jiange = (uchar)(double_curve[7] / 50);
        engineering_test_voltage = ((ProductVoltage(double_curve[0], 1) + 2) / 5) * 5;
    }
    else
    {
        double_pluse_flag = 0;
        VP_PulseW = single_test_width;
        SetFrequency = single_curve_frequency;
        engineering_test_voltage = ((CalcVPVoltage() + 2) / 5) * 5;
    }
    EngineeringNormalizePulses();
    VP_Volt = engineering_test_voltage;
    Update_Hz_Vt_Display();
}

void EngineeringEndTest(void)
{
    if (double_pluse_flag) VP_PulseW = single_test_width;
    double_pluse_flag = 0;
}

void EngineeringApplyVoltage(void)
{
    /* Timer2 refuses new pairs while pending. Finish an existing whole pair
     * before changing its charging reference; never write between its pulses.
     */
    if (engineering_voltage_pending && !Pulse_time_flag)
    {
        fnDischangVolt_OutPut_uiA(engineering_test_voltage);
        engineering_voltage_pending = 0;
    }
}

uchar EngineeringAdjustKey(uchar key, uchar ready)
{
    switch (key)
    {
        case 0x73:
            SetFrequency = SetFrequency >= 60 ? 3 : SetFrequency + 1;
            if (open_loop_scheduler_active) open_loop_frequency = SetFrequency;
            return 1;
        case 0x74:
            SetFrequency = SetFrequency <= 3 ? 60 : SetFrequency - 1;
            if (open_loop_scheduler_active) open_loop_frequency = SetFrequency;
            return 1;
        case 0x75:
        case 0x76:
            /* Inhibit new pairs before changing the 16-bit target. */
            if (ready) engineering_voltage_pending = 1;
            if (key == 0x75)
                engineering_test_voltage = engineering_test_voltage >= 800 ? 0 :
                    (engineering_test_voltage > 795 ? 800 : engineering_test_voltage + 5);
            else
                engineering_test_voltage = engineering_test_voltage == 0 ? 800 :
                    (engineering_test_voltage < 5 ? 0 : engineering_test_voltage - 5);
            VP_Volt = engineering_test_voltage;
            if (ready) EngineeringApplyVoltage();
            return 1;
        case 0x80:
            if (ready) return 0;
            EngineeringNormalizePulses();
            Pulse_time = Pulse_time >= 99 ? 1 : Pulse_time + 1;
            VP_PulseW = (uint)Pulse_time * 50;
            EngineeringNormalizePulses();
            return 2;
        case 0x7A:
            if (ready) return 0;
            EngineeringNormalizePulses();
            Pulse_jiange = Pulse_jiange >= 60 ? 1 : Pulse_jiange + 1;
            return 3;
        default: return 0;
    }
}

uchar EngineeringToggleMask(uchar key)
{
    uchar mask;
    switch (key)
    {
        case 0x68: mask = 0x02; break;
        case 0x69: mask = 0x80; break;
        case 0x6A: mask = 0x40; break;
        case 0x6B: mask = 0x01; break;
        case 0x6C: mask = 0x10; break;
        case 0x6D: mask = 0x04; break;
        case 0x6E: mask = 0x08; break;
        default: return 0;
    }
    ucMaskByte ^= mask;
    return 1;
}
