#include "include\includes.h"

/* New A-channel supply: pin 6 low ignites/holds, pin 3 low reports success.
 * The board optocoupler presents success as P6.1 high to the MCU.
 */
volatile uchar open_loop_10ms_tick = 0;
volatile uchar open_loop_simmer_state = 0; /* 0 off, 1 try, 2 pause, 3 hold, 4 fault */
volatile uchar open_loop_simmer_attempts = 0;
volatile bit open_loop_fault = 0;
volatile uchar open_loop_pulse_stage = 0;  /* 1 first pulse, 2 gap, 3 second pulse */
static uchar simmer_stamp;
static bit saved_pt0;
static uint idata reload_first;
static uint idata reload_gap;
static uint idata reload_second;

void OpenLoopStopPulses(void)
{
    ET2 = 0;
    ET0 = 0;
    TR2 = 0;
    TR0 = 0;
    PULSE = 0;
    TF0 = 0;
    TF2 = 0;
    EXF2 = 0;
    Pulse_time_flag = 0;
    open_loop_pulse_stage = 0;
    if (open_loop_scheduler_active) PT0 = saved_pt0;
    open_loop_scheduler_active = 0;
    CCDFD = 1;
    CNL = 1;                /* Energy feedback integrator is unused. */
}

void OpenLoopSimmerOff(void)
{
    CYR_A = YR_Close;
    CYR_B = YR_Close;
    yra_flag = 0;
    yrb_flag = 0;
    open_loop_simmer_state = 0;
    open_loop_simmer_attempts = 0;
}

void OpenLoopSimmerStart(void)
{
    OpenLoopSimmerOff();
    open_loop_simmer_attempts = 1;
    simmer_stamp = open_loop_10ms_tick;
    open_loop_simmer_state = 1;
    yra_flag = 1;
    CYR_A = YR_Open;
}

void OpenLoopSimmerService(void)
{
    uchar elapsed;
    elapsed = (uchar)(open_loop_10ms_tick - simmer_stamp);
    if (open_loop_simmer_state == 1)
    {
        if (P6 & 0x02)
            open_loop_simmer_state = 3;
        else if (elapsed >= 50)
        {
            CYR_A = YR_Close;
            simmer_stamp = open_loop_10ms_tick;
            if (open_loop_simmer_attempts >= 3)
            {
                yra_flag = 0;
                open_loop_simmer_state = 4;
            }
            else open_loop_simmer_state = 2;
        }
    }
    else if (open_loop_simmer_state == 2 && elapsed >= 50)
    {
        open_loop_simmer_attempts++;
        simmer_stamp = open_loop_10ms_tick;
        CYR_A = YR_Open;
        open_loop_simmer_state = 1;
    }
    else if (open_loop_simmer_state == 3 && !(P6 & 0x02))
    {
        CYR_A = YR_Close;
        yra_flag = 0;
        open_loop_simmer_state = 4;
    }
}

void OpenLoopStartPulses(void)
{
    OpenLoopStopPulses();
    NormalizeOpenLoopPulseParams();
    /* One timer interrupt per edge, rather than stopping/reloading every 50 us.
     * One 50 us unit is 92.16 counts at SYSCLK/12 = 1.8432 MHz.
     */
    reload_first = (uint)(65536UL - ((ulong)Pulse_time * 2304UL + 12UL) / 25UL);
    reload_second = (uint)(65536UL - ((ulong)Pulse_time2 * 2304UL + 12UL) / 25UL);
    reload_gap = 0;
    if (double_pluse_flag)
        reload_gap = (uint)(65536UL - ((ulong)(Pulse_jiange - Pulse_time) * 2304UL + 12UL) / 25UL);
    open_loop_frequency = SetFrequency;
    if (open_loop_frequency < 3) open_loop_frequency = 3;
    if (open_loop_frequency > 60) open_loop_frequency = 60;
    open_loop_phase = 10017 - open_loop_frequency;
    open_loop_fault = 0;
    saved_pt0 = PT0;
    PT0 = 1;                /* Pulse edges may preempt ordinary serial/Timer2 ISRs. */
    TMOD = (TMOD & 0xF0) | 0x01;
    biChoiceT2Fun = T2Fun1;
    capture = T2SpringDischarge_DingWei;
    T2CON = 0;
    RCAP2H = 0xFF;
    RCAP2L = 0x48;
    TH2 = RCAP2H;
    TL2 = RCAP2L;
    TF2 = 0;
    EXF2 = 0;
    open_loop_scheduler_active = 1;
    ET2 = 1;
    TR2 = 1;
}

void OpenLoopTimer2Tick(void)
{
    if (!TF2)
    {
        EXF2 = 0;
        return;
    }
    TF2 = 0;
    EXF2 = 0;
    /* Loss of charged feedback pauses new pairs; it MUST NOT remove the
     * charging reference or cut short a pair that has already started.
     */
    if (!(P4 & 0x40) || !(P6 & 0x02) || CYR_A != YR_Open)
    {
        PULSE = 0;
        ET0 = 0;
        TR0 = 0;
        TF0 = 0;
        Pulse_time_flag = 0;
        open_loop_pulse_stage = 0;
        if (!(P6 & 0x02) || CYR_A != YR_Open) open_loop_fault = 1;
        return;
    }
    if (open_loop_fault) return;
    open_loop_phase += open_loop_frequency;
    if (open_loop_phase >= 10017)
    {
        open_loop_phase -= 10017;
        if (!Pulse_time_flag && (P6 & 0x10))
        {
            TR0 = 0;
            TL0 = (uchar)reload_first;
            TH0 = (uchar)(reload_first >> 8);
            TF0 = 0;
            open_loop_pulse_stage = 1;
            Pulse_time_flag = 1;
            ET0 = 1;
            PULSE = 1;
            TR0 = 1;
        }
    }
}

void OpenLoopTimer0Edge(void)
{
    /* End the current high level before accounting or preparing the next edge. */
    PULSE = 0;
    TR0 = 0;
    TF0 = 0;
    if (!Pulse_time_flag || !(P4 & 0x40) || !(P6 & 0x02) || CYR_A != YR_Open)
    {
        ET0 = 0;
        Pulse_time_flag = 0;
        open_loop_pulse_stage = 0;
        if (!(P6 & 0x02) || CYR_A != YR_Open) open_loop_fault = 1;
        return;
    }
    if (open_loop_pulse_stage == 1 && double_pluse_flag)
    {
        TL0 = (uchar)reload_gap;
        TH0 = (uchar)(reload_gap >> 8);
        open_loop_pulse_stage = 2;
        TR0 = 1;
    }
    else if (open_loop_pulse_stage == 2)
    {
        TL0 = (uchar)reload_second;
        TH0 = (uchar)(reload_second >> 8);
        open_loop_pulse_stage = 3;
        PULSE = 1;
        TR0 = 1;
    }
    else
    {
        ET0 = 0;
        Pulse_time_flag = 0;
        open_loop_pulse_stage = 0;
        TotalPulse_U++;
        CurPulse++;
        ucDischangingDianJi_T2overflows = 0;
    }
}
