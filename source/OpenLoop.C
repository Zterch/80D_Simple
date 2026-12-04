#include "include\includes.h"

/* New A-channel supply: pin 6 low ignites/holds, pin 3 low reports success.
 * The board optocoupler presents success as P6.1 high to the MCU.
 */
volatile uchar open_loop_10ms_tick = 0;
volatile uchar open_loop_simmer_state = 0; /* 0 off, 1 try, 2 pause, 3 hold, 4 fault */
volatile uchar open_loop_simmer_attempts = 0;
volatile bit open_loop_fault = 0;
volatile uchar open_loop_pulse_stage = 0;  /* 1 first pulse, 2 gap, 3 second pulse */
volatile bit normal_drain_active = 0;
volatile uchar normal_drain_emitted = 0;
volatile bit normal_drain_auto = 0;
volatile bit normal_drain_done = 0;
static uchar drain_goal;
static uint idata drain_remaining;
static uchar simmer_stamp;
static bit saved_pt0;
static bit first_trigger_pending;
/* First-trigger diagnostic:100us units and reason bits1=charge,2=DS18bus.
 * Read after pedal release; reset on each new pulse scheduler start.
 */
volatile uint idata ol_diag_first_wait_ticks = 0;
volatile uchar ol_diag_first_wait_reason = 0;
static uint idata reload_first;
static uint idata reload_gap;
static uint idata reload_second;

/* Read these only after releasing the pedal. They reset on the next pedal run.
 * Ready snapshots describe the digital feedback, not stored or optical energy.
 * Gap observations are sampled by Timer2 (about 100 us), so short transitions
 * may be missed. No diagnostic value changes the fixed pair timing policy.
 */
volatile uint idata ol_diag_first_count = 0;
volatile uint idata ol_diag_second_count = 0;
volatile uint idata ol_diag_second_not_ready_count = 0;
volatile uint idata ol_diag_first_ticks = 0;
volatile uint idata ol_diag_second_ticks = 0;
volatile uint idata ol_diag_gap_ticks = 0;
volatile uchar ol_diag_first_end_ready = 0;
volatile uchar ol_diag_second_start_ready = 0;
volatile uchar ol_diag_gap_saw_not_ready = 0;
volatile uchar ol_diag_gap_ready_returned = 0;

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
    normal_drain_active = 0;
    normal_drain_auto = 0;
    normal_drain_done = 0;
    first_trigger_pending = 0;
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

/* All times use 50 us units; spacing is first-rise to second-rise.
 * At least one unit LOW is required for two distinct electrical pulses.
 */
bit OpenLoopTimingValid(void)
{
    return !double_pluse_flag || Pulse_jiange > Pulse_time;
}

void OpenLoopStartPulses(void)
{
    OpenLoopStopPulses();
    if (normal_flow_active) ProductPreparePulseParams();
    else EngineeringNormalizePulses();
    if (!OpenLoopTimingValid()) { open_loop_fault = 1; return; }
    /* One timer interrupt per edge, rather than stopping/reloading every 50 us.
     * One 50 us unit is 92.16 counts at SYSCLK/12 = 1.8432 MHz.
     */
    reload_first = (uint)(65536UL - ((ulong)Pulse_time * 2304UL + 12UL) / 25UL);
    reload_second = (uint)(65536UL - ((ulong)Pulse_time2 * 2304UL + 12UL) / 25UL);
    reload_gap = 0;
    if (double_pluse_flag)
        reload_gap = (uint)(65536UL - (((ulong)Pulse_jiange * 2304UL + 12UL) / 25UL -
                           (uint)(65536UL - reload_first)));
    ol_diag_first_ticks = (uint)(65536UL - reload_first);
    ol_diag_second_ticks = (uint)(65536UL - reload_second);
    ol_diag_gap_ticks = double_pluse_flag ? (uint)(65536UL - reload_gap) : 0;
    ol_diag_first_count = 0;
    ol_diag_first_wait_ticks = 0;
    ol_diag_first_wait_reason = 0;
    first_trigger_pending = 1;
    ol_diag_second_count = 0;
    ol_diag_second_not_ready_count = 0;
    ol_diag_first_end_ready = 0;
    ol_diag_second_start_ready = 0;
    ol_diag_gap_saw_not_ready = 0;
    ol_diag_gap_ready_returned = 0;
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

/* Short discharge: 30..50 periods, 200 us high, 10 ms period.
 * Timer-driven and abortable; charge-ready is deliberately not required for
 * consuming residual charge with a zero charging reference.
 */
void OpenLoopStartDrain(uchar periods, bit automatic)
{
    normal_parameters_pending = 1;
    OpenLoopStartPulses();
    if (!open_loop_scheduler_active) { normal_parameters_pending = 0; return; }
    normal_drain_emitted = 0;
    reload_first = (uint)(65536UL - 369UL);
    if (periods < 30) periods = 30;
    if (periods > 50) periods = 50;
    drain_goal = periods;
    drain_remaining = ((uint)periods * 10017UL + 50) / 100;
    normal_drain_auto = automatic;
    normal_drain_active = 1;
    open_loop_frequency = 100;
    open_loop_phase = 9917;
    normal_parameters_pending = 0;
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
    if (normal_flow_active)
    {
        if (!normal_flow_fault) normal_flow_fault = NormalFlowInterlock();
        if (normal_flow_fault || normal_stop_requested)
        {
            PULSE = 0;
            ET0 = 0;
            TR0 = 0;
            TF0 = 0;
            Pulse_time_flag = 0;
            open_loop_pulse_stage = 0;
            if (normal_flow_fault) open_loop_fault = 1;
            return;
        }
    }
    if ((normal_drain_active && normal_drain_auto ? (P4 & 0x40) : !(P4 & 0x40)) ||
        !(P6 & 0x02) || CYR_A != YR_Open)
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
    if (normal_flow_active && normal_parameters_pending) return;
    if (normal_drain_active)
    {
        if (drain_remaining) drain_remaining--;
        else normal_drain_done = 1;
        if (normal_drain_done || normal_drain_emitted >= drain_goal) return;
    }
    if (!normal_flow_active && engineering_voltage_pending) return;
    if (open_loop_pulse_stage == 2)
    {
        if (!(P6 & 0x10)) ol_diag_gap_saw_not_ready = 1;
        else if (ol_diag_gap_saw_not_ready) ol_diag_gap_ready_returned = 1;
    }
    /* Before the first group, retry readiness every100us instead of waiting
     * another full frequency period after one missed ready observation.
     * Later groups retain the requested periodic upper rate.
     */
    if (!first_trigger_pending) open_loop_phase += open_loop_frequency;
    if (first_trigger_pending || open_loop_phase >= 10017)
    {
        if (!first_trigger_pending) open_loop_phase -= 10017;
        if (!Pulse_time_flag && !ds18_bus_busy && ((P6 & 0x10) || normal_drain_active))
        {
            if (first_trigger_pending)
            {
                first_trigger_pending = 0;
                open_loop_phase = 0;
            }
            ol_diag_first_count++;
            if (normal_drain_active) normal_drain_emitted++;
            if (normal_flow_active && product_actual_pulses < 0xFFFFFFFEUL) product_actual_pulses++;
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
        else if (first_trigger_pending)
        {
            if (ol_diag_first_wait_ticks < 65535) ol_diag_first_wait_ticks++;
            ol_diag_first_wait_reason = (!(P6 & 0x10) && !normal_drain_active ? 1 : 0) |
                (ds18_bus_busy ? 2 : 0);
        }
    }
}

void OpenLoopTimer0Edge(void)
{
    /* End the current high level before accounting or preparing the next edge. */
    PULSE = 0;
    TR0 = 0;
    TF0 = 0;
    if (normal_flow_active)
    {
        if (!normal_flow_fault) normal_flow_fault = NormalFlowInterlock();
        if (normal_flow_fault || normal_stop_requested)
        {
            ET0 = 0;
            Pulse_time_flag = 0;
            open_loop_pulse_stage = 0;
            if (normal_flow_fault) open_loop_fault = 1;
            return;
        }
    }
    if (!Pulse_time_flag ||
        (normal_drain_active && normal_drain_auto ? (P4 & 0x40) : !(P4 & 0x40)) ||
        !(P6 & 0x02) || CYR_A != YR_Open)
    {
        ET0 = 0;
        Pulse_time_flag = 0;
        open_loop_pulse_stage = 0;
        if (!(P6 & 0x02) || CYR_A != YR_Open) open_loop_fault = 1;
        return;
    }
    if (open_loop_pulse_stage == 1 && double_pluse_flag && !normal_drain_active)
    {
        ol_diag_first_end_ready = (P6 & 0x10) ? 1 : 0;
        ol_diag_gap_saw_not_ready = !ol_diag_first_end_ready;
        ol_diag_gap_ready_returned = 0;
        TL0 = (uchar)reload_gap;
        TH0 = (uchar)(reload_gap >> 8);
        open_loop_pulse_stage = 2;
        TR0 = 1;
    }
    else if (open_loop_pulse_stage == 2)
    {
        ol_diag_second_start_ready = (P6 & 0x10) ? 1 : 0;
        ol_diag_second_count++;
        if (normal_flow_active && product_actual_pulses < 0xFFFFFFFEUL) product_actual_pulses++;
        if (!ol_diag_second_start_ready) ol_diag_second_not_ready_count++;
        else if (ol_diag_gap_saw_not_ready) ol_diag_gap_ready_returned = 1;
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
        if (!normal_drain_active)
        {
            if (TotalPulse_U < 0xFFFFFFFEUL) TotalPulse_U++;
            CurPulse++;
        }
        ucDischangingDianJi_T2overflows = 0;
    }
}
