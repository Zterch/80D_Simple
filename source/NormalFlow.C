#include "include\includes.h"

volatile bit normal_flow_active = 0;
volatile uchar normal_flow_fault = 0;
volatile uchar normal_flow_state = 0;
volatile bit normal_stop_requested = 0;
volatile bit normal_parameters_pending = 0;
static bit dust_drain_pending;
static uchar energy_reference[3];
/* mode, energy(0.1J), Hz, V, first/second/rising-spacing(us), DAC code. */
volatile uint xdata normal_applied[8];
static uchar session_frequency;
bit normal_selftest_pending = 0;
static uchar selftest_stage, selftest_stamp;
static bit selftest_power_wait;
static uchar last_message = 255;
static uchar history_next;
static uchar history_count;
/* First18bytes are the only nonzero payload in a32byte legacy record. */
static uchar xdata history_pending[NF_HISTORY_SLOTS][18];
static uchar history_pending_count;
static bit history_meta_pending, history_write_failed;
static uchar clock_bcd[6];
static uint idata history_address;
static uchar xdata history_record[NF_HISTORY_SIZE];
static uchar session_energy;
static bit session_open;
static ulong session_ticks;
static ulong session_first_total;
static ulong session_first_pulses;
static uchar time_stamp;

static uint UserVoltage(void)
{
    if (!SetEnergy_left) return 0;
    return ProductUserVoltage(SetEnergy_left);
}

static uchar ReadByte(uint address)
{
    read_data(0xA0, address, qushuzu, 1);
    return qushuzu[0];
}

static void WriteByte(uint address, uchar value)
{
    saveshuzu[0] = value;
    write_data(0xA0, address, saveshuzu, 1);
    if (!eeprom_last_ok) history_write_failed = 1;
}


static void WriteLong(uint address, ulong value)
{
    uchar i;
    for (i = 0; i < 4; i++)
        WriteByte(address + i, (uchar)(value >> (24 - i * 8)));
}

static uchar EnergyMaximum(void)
{
    uchar band;
    static uchar code narrow[] = {40,30,25,20,10,5};
    static uchar code wide[] = {30,20,15,10,0,0};
    /* Popcorn:3..15 groups/s, limits in0.1J, independent of single modes. */
    static uchar code popcorn[] = {30,50,60,60,40,30,20,20,10,10,5,5,5};
    if (product_mode == MODE_POPCORN)
    {
        if (SetFrequency < 3) SetFrequency = 3;
        if (SetFrequency > 15) SetFrequency = 15;
        return popcorn[SetFrequency - 3];
    }
    if (SetFrequency < 8) SetFrequency = 8;
    if (SetFrequency > 20) SetFrequency = 20;
    band = SetFrequency <= 10 ? 0 : (SetFrequency - 9) / 2;
    return product_mode == MODE_DUST ? wide[band] : narrow[band];
}

static void NormalizeUser(void)
{
    uchar maximum = EnergyMaximum();
    if (!maximum) SetEnergy_left = 0;
    else
    {
        if (SetEnergy_left < minEner) SetEnergy_left = minEner;
        if (SetEnergy_left > maximum) SetEnergy_left = maximum;
    }
    SetEnergy_right = 0;
    SetFrequency_right = 0;
    CYR_B = YR_Close;
    Select_Laser = ALight;
    CA = 1;
    CB = 0;
}

static uchar TemperatureFault(void)
{
    /* No locals or interrupt masking. The driver publishes an atomic byte. */
    if (!ds18_valid || ds18_age_ticks >= 250 || ds18_thermal_state > 2) return NF_TEMP_SENSOR;
    if (ds18_thermal_state == 1) return NF_WATER_TEMP;
    if (ds18_thermal_state == 2) return NF_TEMP_HIGH;
    return NF_OK;
}

static bit IsTemperatureFault(uchar fault)
{
    return fault == NF_WATER_TEMP || fault == NF_TEMP_HIGH || fault == NF_TEMP_SENSOR;
}

/* No delays, cached inputs, local variables, UI, EEPROM or motor/ADC calls.
 * This same predicate is called from the foreground and pulse interrupts.
 * A-only wiring: unused B inputs do not participate.
 */
uchar NormalFlowInterlock(void)
{
    if (MB_ST_YC)
    {
        if (!ds18_valid || ds18_age_ticks >= 250 || ds18_thermal_state > 2) return NF_TEMP_SENSOR;
        if (ds18_thermal_state == 1) return NF_WATER_TEMP;
        if (ds18_thermal_state == 2) return NF_TEMP_HIGH;
    }
    if (MB_SLQSL_AB && !(P5 & 0x10)) return NF_WATER_FLOW;
    if (MB_SDY_AB && (P6 & 0x08)) return NF_POWER;
    if (MB_SLS && !(P4 & 0x20)) return NF_DOOR;
    if (MB_SGX && (P4 & 0x10)) return NF_FIBER;
    /* New system has no water-level sensor. Ignore P5.3 and legacy MB_SYM. */
    if (P4 & 0x80) return NF_RIGHT_PEDAL;
    return NF_OK;
}

void NormalFlowHoldStop(void)
{
    OpenLoopStopPulses();
    normal_parameters_pending = 0;
    fnDischangVolt_OutPut_uiA(0);
    fnDischangVolt_OutPut_uiB(0);
    CWGZ = GZ_Close;
    biDischanging = Dischanging_No;
    normal_flow_state = 0;
}

void NormalFlowStop(void)
{
    NormalFlowHoldStop();
    OpenLoopSimmerOff();
}

static bit AdjustUser(uchar key)
{
    switch (key)
    {
        case 0: if (SetFrequency > (product_mode == MODE_POPCORN ? 3 : 8)) SetFrequency--; break;
        case 1: if (SetFrequency < (product_mode == MODE_POPCORN ? 15 : 20)) SetFrequency++; break;
        case 2: if (SetEnergy_left > minEner) SetEnergy_left--; break;
        case 3: if (SetEnergy_left < EnergyMaximum()) SetEnergy_left++; break;
        default: return 0;
    }
    NormalizeUser();
    return 1;
}

/* Preserve the highest charging target until normal firing or a completed
 * discharge establishes a new baseline. Button-sized decreases accumulate.
 */
static uchar EnergyDrainPeriods(void)
{
    uchar drop, span;
    if (!SetEnergy_left || energy_reference[product_mode] <= SetEnergy_left) return 0;
    drop = energy_reference[product_mode] - SetEnergy_left;
    if (drop <= 10) return 0;
    span = EnergyMaximum();
    span = span > minEner ? span - minEner : 0;
    if (drop >= span || span <= 11) return 50;
    return 30 + ((uint)(drop - 11) * 20 + (span - 11) / 2) / (span - 11);
}

static void ApplyUserVoltage(void)
{
    VP_Volt = UserVoltage();
    fnDischangVolt_OutPut_uiA(dust_drain_pending ? 0 : VP_Volt);
    if (VP_Volt && !dust_drain_pending && SetEnergy_left > energy_reference[product_mode])
        energy_reference[product_mode] = SetEnergy_left;
    normal_applied[0] = product_mode;
    normal_applied[1] = SetEnergy_left;
    normal_applied[2] = SetFrequency;
    normal_applied[3] = VP_Volt;
    normal_applied[4] = (uint)Pulse_time * 50;
    normal_applied[5] = double_pluse_flag ? (uint)Pulse_time2 * 50 : 0;
    normal_applied[6] = double_pluse_flag ? (uint)Pulse_jiange * 50 : 0;
    normal_applied[7] = ((uint)DAC0H << 8) | DAC0L;
}

/* Called while the normal maintenance screen holds the ignition command. */
void NormalFlowMetricsService(void)
{
    DS18B20_Service();
    if (!normal_flow_fault) normal_flow_fault = NormalFlowInterlock();
    if (!normal_flow_fault && open_loop_simmer_state)
    {
        OpenLoopSimmerService();
        if (open_loop_simmer_state == 4) normal_flow_fault = NF_SIMMER;
    }
    if (normal_flow_fault) NormalFlowStop();
}

/* Main status uses the user VP area; number fields retain ASCII encoding. */
static void StatusText(uchar message)
{
    uchar i;
    char code *text;
    if (last_message == message) return;
    last_message = message;
    switch (message)
    {
        case NF_WATER_TEMP: text = "\xCB\xAE\xCE\xC2\xB9\xFD\xB5\xCD"; break;
        case NF_TEMP_HIGH: text = "\xCB\xAE\xCE\xC2\xB9\xFD\xB8\xDF\xC7\xEB\xB5\xC8\xB4\xFD"; break;
        case NF_TEMP_SENSOR: text = "\xCB\xAE\xCE\xC2\xB4\xAB\xB8\xD0\xD2\xEC\xB3\xA3"; break;
        case NF_WATER_FLOW: text = "\xCB\xAE\xC1\xF7\xB3\xF6\xB4\xED"; break;
        case NF_POWER: text = "\xB5\xE7\xD4\xB4\xB9\xCA\xD5\xCF"; break;
        case NF_DOOR: text = "\xC7\xEB\xB9\xD8\xC3\xC5"; break;
        case NF_FIBER: text = "\xC7\xEB\xB2\xE5\xC8\xEB\xB9\xE2\xCF\xCB"; break;
        case NF_WATER_LEVEL: text = "\xCB\xAE\xCE\xBB\xD2\xEC\xB3\xA3"; break;
        case NF_SIMMER_OFF: text = "\xCF\xB5\xCD\xB3\xB9\xCA\xD5\xCF\x33\x34"; break;
        case NF_SIMMER: text = normal_selftest_pending ? "\xCF\xB5\xCD\xB3\xB9\xCA\xD5\xCF\x33\x31" : "\xCF\xB5\xCD\xB3\xB9\xCA\xD5\xCF\x30\x36"; break;
        case NF_SIMMER_RUN: text = "\xCF\xB5\xCD\xB3\xB9\xCA\xD5\xCF\x30\x38"; break;
        case NF_RIGHT_PEDAL: text = "\xC7\xEB\xBC\xEC\xB2\xE9\xBD\xC5\xCC\xA4"; break;
        case 20: text = "\xBD\xF8\xC8\xEB\xB4\xFD\xBB\xFA\xD7\xB4\xCC\xAC"; break;
        case 21: text = "\xC7\xEB\xCB\xC9\xBF\xAA\xBD\xC5\xCC\xA4"; break;
        case 22: text = "\xD4\xA4\xC8\xBC\xBC\xEC\xB2\xE2\xD6\xD0"; break;
        case 23: text = ""; break; /* Suppress progress prompt; clear stale text. */
        case 24: text = "\xBD\xF8\xC8\xEB\xD7\xBC\xB1\xB8\xD7\xB4\xCC\xAC"; break;
        case 25: text = "\xBC\xA4\xB9\xE2\xB7\xA2\xC9\xE4\xD6\xD0"; break;
        case 26: text = "\xBD\xF6\xD6\xA7\xB3\xD6\xD7\xF3\xC2\xB7"; break;
        case 27: text = "\xC7\xEB\xC9\xE8\xD6\xC3\xC4\xA3\xCA\xBD\xC2\xF6\xBF\xED"; break;
        case 29: text = "\xC7\xEB\xBC\xB0\xCA\xB1\xB1\xA3\xD1\xF8\xC9\xE8\xB1\xB8"; break;
        case 31: text = "\xD6\xCE\xC1\xC6\xBB\xFA\xD7\xD4\xBC\xEC\xD6\xD0"; break;
        case 32: text = "\xD4\xA4\xC8\xBC\xB9\xD8\xB1\xD5\xBC\xEC\xB2\xE2"; break;
        case 33: text = "\xD4\xA4\xC8\xBC\xBF\xAA\xC6\xF4\xBC\xEC\xB2\xE2"; break;
        case 35: text = ""; break; /* Suppress progress prompt; clear stale text. */
        case 34: text = "\xB4\xCB\xC6\xB5\xC2\xCA\xBD\xFB\xD6\xB9\xB3\xF6\xB9\xE2"; break;
        case NF_PULSE_TIMING: text = "\xBC\xE4\xB8\xF4\xD0\xEB\xB4\xF3\xD3\xDA\xCA\xD7\xBF\xED"; break;
        case 30: text = "\xC7\xEB\xB1\xA3\xB4\xE6\xC4\xA3\xCA\xBD\xC7\xFA\xCF\xDF"; break;
        default: text = "\xC7\xEB\xD6\xD8\xD0\xC2\xC9\xE8\xD6\xC3\xB2\xCE\xCA\xFD"; break;
    }
    UART0_Senddata(0x5A); UART0_Senddata(0xA5); UART0_Senddata(17);
    UART0_Senddata(0x82); UART0_Senddata(0x30); UART0_Senddata(0x80);
    for (i = 0; i < 14; i++)
    {
        if (*text) UART0_Senddata(*text++);
        else UART0_Senddata(' ');
    }
}

static void WordDisplay(uint vp, uint value)
{
    UART0_Senddata(0x5A); UART0_Senddata(0xA5); UART0_Senddata(5);
    UART0_Senddata(0x82); UART0_Senddata((uchar)(vp >> 8));
    UART0_Senddata((uchar)vp); UART0_Senddata((uchar)(value >> 8));
    UART0_Senddata((uchar)value);
}

void NormalFlowRefresh(void)
{
    NormalizeUser();
    Display_Frequency_left(SetFrequency);
    Display_Energy_left(SetEnergy_left);
    Display_power_left((uint)SetFrequency * SetEnergy_left);
    WordDisplay(0x30A1, UserVoltage());
    WordDisplay(0x30A2, product_mode == MODE_POPCORN ? mode_widths[3] : mode_widths[product_mode]);
    ProductMainLabels();
    ProductTelemetry(1);
}

static void SaveUser(void)
{
    NormalizeUser();
    if (double_pluse_flag)
    {
        SetFrequency_double = SetFrequency;
        SetEnergy_left_double = SetEnergy_left;
        WriteByte(AddressFreq_left_double, SetFrequency);
        WriteByte(AddressEner_left_double, SetEnergy_left);
    }
    else
    {
        SetFrequency_only = SetFrequency;
        SetEnergy_left_only = SetEnergy_left;
        WriteByte(AddressFreq_left, SetFrequency);
        WriteByte(AddressEner_left, SetEnergy_left);
    }
}

static void AimKey(uchar value)
{
    if (value == 6) { if (product_aim_level) ProductAim(product_aim_level - 1); }
    else if (value == 7) { if (product_aim_level < 4) ProductAim(product_aim_level + 1); }
    else ProductAim(value);
}

static void ClockService(void)
{
    uchar i;
    /* The RTC reply is optional. No waiting in boot, Ready or pulse timing. */
    if (real_time_flag)
    {
        real_time_flag = 0;
        for (i = 0; i < 6; i++) clock_bcd[i] = screen_clock_bcd[i];
    }
}

static void FlushHistory(void)
{
    uchar slot, i, checksum;
    if (!history_meta_pending) return;
    history_write_failed = 0;
    while (history_pending_count)
    {
        slot = history_next >= history_pending_count ? history_next - history_pending_count :
            history_next + NF_HISTORY_SLOTS - history_pending_count;
        checksum = 0;
        for (i = 0; i < 32; i++)
        {
            history_record[i] = i < 18 ? history_pending[slot][i] : 0;
            if (i < 30) checksum ^= history_record[i];
        }
        history_record[30] = checksum; history_record[31] = 0xA5;
        history_address = NF_HISTORY_BASE + (uint)slot * NF_HISTORY_SIZE;
        WriteByte(history_address + 31, 0);
        /*32byte slots never cross the EEPROM64byte page boundary. One
         * payload transaction avoids31separate internal write-cycle waits.
         */
        write_data(0xA0, history_address, history_record, 31);
        if (!eeprom_last_ok) history_write_failed = 1;
        if (history_write_failed) return;
        WriteByte(history_address + 31, 0xA5);
        if (history_write_failed) return;
        history_pending_count--;
    }
    WriteByte(NF_HISTORY_META + 2, history_next);
    WriteByte(NF_HISTORY_META + 3, history_count);
    if (!history_write_failed) history_meta_pending = 0;
}

static void FlushRecords(void)
{
    ProductFlushRecords();
    WriteLong(Address_TP_U_HH, TotalPulse_U);
    WriteLong(Address_TJ_U_HH, TotalJoule_U);
    FlushHistory();
}

static void SessionFinish(void)
{
    uchar i;
    uchar checksum = 0;
    ulong energy;
    ulong groups;
    uint elapsed_minutes10;
    if (normal_drain_emitted)
    {
        ProductRecord(normal_drain_emitted, 100);
        normal_drain_emitted = 0;
    }
    if (!session_open) return;
    session_open = 0;
    groups = TotalPulse_U - session_first_total;
    /* A stop between the two edges of a pair still emitted its first pulse. */
    if (product_actual_pulses > session_first_pulses + groups * (double_pluse_flag ? 2UL : 1UL)) groups++;
    if (!groups) { ProductRecord(0, session_frequency); return; }
    energy = groups * session_energy;
    TotalPulse_benci += groups;
    TotalJoule_benci += energy;
    TotalJoule_benci_1 = TotalJoule_benci / 10UL;
    TotalJoule_U = TotalJoule_U > 0xFFFFFFFEUL - energy ? 0xFFFFFFFEUL : TotalJoule_U + energy;
    Totalminutes_benci += (float)groups / session_frequency / 6.0;
    ProductRecord(groups, session_frequency);
    if (!product_defer_records)
    {
        WriteLong(Address_TP_U_HH, TotalPulse_U);
        WriteLong(Address_TJ_U_HH, TotalJoule_U);
    }
    for (i = 0; i < NF_HISTORY_SIZE; i++) history_record[i] = 0;
    for (i = 0; i < 6; i++) history_record[i] = clock_bcd[i];
    history_record[6] = (uchar)(groups >> 16);
    history_record[7] = (uchar)(groups >> 8);
    history_record[8] = (uchar)groups;
    history_record[9] = (uchar)(energy >> 16);
    history_record[10] = (uchar)(energy >> 8);
    history_record[11] = (uchar)energy;
    elapsed_minutes10 = (uint)(groups / ((ulong)session_frequency * 6UL));
    history_record[12] = (uchar)(elapsed_minutes10 >> 8);
    history_record[13] = (uchar)elapsed_minutes10;
    history_record[15] = session_frequency;
    history_record[16] = session_energy;
    history_record[17] = double_pluse_flag;
    for (i = 0; i < 30; i++) checksum ^= history_record[i];
    history_record[30] = checksum;
    history_record[31] = 0xA5;
    for (i = 0; i < 18; i++) history_pending[history_next][i] = history_record[i];
    if (history_pending_count < NF_HISTORY_SLOTS) history_pending_count++;
    history_meta_pending = 1;
    history_next++;
    if (history_next >= NF_HISTORY_SLOTS) history_next = 0;
    if (history_count < NF_HISTORY_SLOTS) history_count++;
    if (!product_defer_records) FlushHistory();
}

void NormalFlowInit(void)
{
    uchar i;
    normal_flow_active = 1;
    dust_drain_pending = 0;
    for (i = 0; i < 3; i++) energy_reference[i] = 0;
    NormalFlowStop();
    normal_flow_fault = 0;
    normal_selftest_pending = 1; selftest_stage = 0; selftest_power_wait = 0;
    biTestDianji = notTestDianji;
    PCA0CPM0 = 0;
    ucMaskByte = ReadByte(Address_ucMaskByte);
    SetFrequency_only = ReadByte(AddressFreq_left);
    if (SetFrequency_only < 8) SetFrequency_only = 8;
    if (SetFrequency_only > 20) SetFrequency_only = 20;
    SetFrequency_double = ReadByte(AddressFreq_left_double);
    if (SetFrequency_double < 3) SetFrequency_double = 3;
    if (SetFrequency_double > 15) SetFrequency_double = 15;
    SetEnergy_left_only = ReadByte(AddressEner_left);
    if (SetEnergy_left_only < minEner || SetEnergy_left_only > maxEner) SetEnergy_left_only = minEner;
    SetEnergy_left_double = ReadByte(AddressEner_left_double);
    if (SetEnergy_left_double < minEner || SetEnergy_left_double > maxEner) SetEnergy_left_double = minEner;
    ProductSelectMode(MODE_FRAGMENT);
    SetFrequency = SetFrequency_only;
    SetEnergy_left = SetEnergy_left_only;
    /* ProductInit loaded and validated the canonical statistics already. */
    ProductStatsBoot();
    TotalPulse_benci = 0;
    TotalJoule_benci = 0;
    TotalJoule_benci_1 = 0;
    Totalminutes_benci = 0;
    if (ReadByte(NF_HISTORY_META) != 0x4F || ReadByte(NF_HISTORY_META + 1) != 0x4C)
    {
        history_next = 0;
        history_count = 0;
        WriteByte(NF_HISTORY_META + 2, 0);
        WriteByte(NF_HISTORY_META + 3, 0);
        WriteByte(NF_HISTORY_META, 0x4F);
        WriteByte(NF_HISTORY_META + 1, 0x4C);
    }
    else
    {
        history_next = ReadByte(NF_HISTORY_META + 2);
        history_count = ReadByte(NF_HISTORY_META + 3);
        if (history_next >= NF_HISTORY_SLOTS) history_next = 0;
        if (history_count > NF_HISTORY_SLOTS) history_count = 0;
    }
    for (i = 0; i < 6; i++) clock_bcd[i] = 0;
    Flag_ShowFeedBack = 0; /* No optical feedback exists in this product. */
    ProductAim(2);
    ValidateVPParams();
    NormalizeUser();
    for (i = 0; i < 6; i++) tuijian_database[i][2] = 0;
    change_picture(UI_MAIN);
    NormalFlowRefresh();
    read_realtime();
}

static void SelfTestService(void)
{
    uchar fault;
    if (!normal_selftest_pending) return;
    if (normal_flow_fault && !selftest_stage) selftest_stage = 4;
    if (!selftest_stage)
    {
        CJDQ = JDQ_Open;
        StatusText(31);
        selftest_stamp = open_loop_10ms_tick; selftest_stage = 1;
        return;
    }
    if (selftest_stage == 1)
    {
        if ((uchar)(open_loop_10ms_tick - selftest_stamp) < 100) return;
        selftest_stage = 4;
    }
    /* Re-read all interlocks even while waiting on another input or on a
     * latched ignition failure. The first currently failing input wins;
     * an old water-flow message must never hide a newly missing sensor.
     */
    fault = NormalFlowInterlock();
    if (fault || (P4 & 0x40))
    {
        NormalFlowStop(); selftest_stage = 4;
        if (fault == NF_POWER)
        {
            CJDQ = JDQ_Close; selftest_power_wait = 1;
        }
        StatusText(fault ? fault : 21); return;
    }
    if (selftest_power_wait)
    {
        CJDQ = JDQ_Open; selftest_power_wait = 0;
        selftest_stamp = open_loop_10ms_tick; selftest_stage = 1;
        StatusText(31); return;
    }
    /* Pre-ignition OFF/ON failures still require explicit standby/reset. */
    if (normal_flow_fault) { StatusText(normal_flow_fault); return; }
    if (selftest_stage == 4)
    {
        OpenLoopSimmerOff(); StatusText(32);
        selftest_stamp = open_loop_10ms_tick; selftest_stage = 2;
    }
    else if (selftest_stage == 2)
    {
        if ((uchar)(open_loop_10ms_tick - selftest_stamp) < 100) return;
        if (P6 & 2) { CJDQ = JDQ_Close; normal_flow_fault = NF_SIMMER_OFF; StatusText(NF_SIMMER_OFF); return; }
        OpenLoopSimmerStart(); StatusText(33); selftest_stage = 3;
    }
    else
    {
        OpenLoopSimmerService();
        if (open_loop_simmer_state == 4)
        {
            NormalFlowStop(); CJDQ = JDQ_Close; normal_flow_fault = NF_SIMMER;
            StatusText(NF_SIMMER); return;
        }
        if (open_loop_simmer_state == 3)
        {
            /* Keep successful ignition through standby and Ready transitions. */
            NormalFlowHoldStop(); normal_selftest_pending = 0; StatusText(20);
        }
    }
}

uchar NormalFlowStandby(void)
{
    uchar key;
    uchar fault;
    NormalFlowHoldStop();
    SessionFinish();
    if (normal_selftest_pending) selftest_stage = 0;
    normal_stop_requested = 0;
    last_message = 255;
    NormalFlowRefresh();
    while (1)
    {
        ClockService();
        DS18B20_Service();
        ProductTelemetry(0);
        SelfTestService();
        if (!normal_selftest_pending)
        {
            if (IsTemperatureFault(normal_flow_fault) && (!MB_ST_YC || !TemperatureFault()))
                normal_flow_fault = 0;
            fault = NormalFlowInterlock();
            if (fault) NormalFlowStop();
            else if (!normal_flow_fault && open_loop_simmer_state == 0)
            { CJDQ = JDQ_Open; OpenLoopSimmerStart(); }
            else if (!normal_flow_fault && open_loop_simmer_state != 4)
            {
                OpenLoopSimmerService();
                if (open_loop_simmer_state == 4) normal_flow_fault = NF_SIMMER;
            }
            if (fault) StatusText(fault);
            else if (P4 & 0x40) StatusText(21);
            else if (normal_flow_fault) StatusText(normal_flow_fault);
            else if (open_loop_simmer_state != 3) StatusText(22);
            else if (product_mode == MODE_POPCORN && mode_widths[5] <= mode_widths[3]) StatusText(NF_PULSE_TIMING);
            else if (!SetEnergy_left) StatusText(34);
            else StatusText(!ProductModeCalibrated() ? 30 : (ProductMaintenanceDue() ? 29 : 20));
        }
        if (rinterrupt_ld == rinterrupt_Yes)
        {
            rinterrupt_ld = rinterrupt_No;
            AimKey(aim_key_val);
        }
        if (rinterrupt != rinterrupt_Yes) continue;
        rinterrupt = rinterrupt_No;
        key = key_val;
        switch (key)
        {
            case 0x0C:
                if (normal_flow_fault) NormalFlowStop();
                normal_flow_fault = 0;
                if (normal_selftest_pending) { selftest_stage = 0; NormalFlowStop(); }
                continue;
            case 0: case 1: case 2: case 3: AdjustUser(key); break;
            case 0x04: case 0x05: case 0x06: case 0x07:
                StatusText(26); continue;
            case 0x08: continue; /* No legacy preset controls on the new main page. */
            case 0x09: NormalFlowHoldStop(); return 4; /* User maintenance totals page. */
            case 0x0B: fls_flag = !fls_flag; if (!fls_flag) Pwm_LD(pwm_ld_data); break;
            case 0x0E: AimKey(onf_flag ? 2 : 0); break;
            case 0x18: case 0x19: StatusText(27); continue; /* Use calibrated curve PW. */
            case 0x1A: case 0x1B: case 0x1C:
                SaveUser();
                key = key == 0x1B ? MODE_POPCORN : (key == 0x1C ? MODE_DUST : MODE_FRAGMENT);
                if (key != product_mode)
                {
                    dust_drain_pending = key == MODE_DUST;
                    energy_reference[key] = 0; /* Mode changes do not cause an energy-drop drain. */
                }
                ProductSelectMode(key);
                SetFrequency = double_pluse_flag ? SetFrequency_double : SetFrequency_only;
                SetEnergy_left = double_pluse_flag ? SetEnergy_left_double : SetEnergy_left_only;
                break;
            case 0x0D:
                if (normal_selftest_pending) continue;
                if (normal_flow_fault) { StatusText(normal_flow_fault); continue; }
                ProductPreparePulseParams();
                if (!OpenLoopTimingValid()) { StatusText(NF_PULSE_TIMING); continue; }
                if (!ProductModeCalibrated()) { StatusText(30); continue; }
                if (!SetEnergy_left) { StatusText(34); continue; }
                normal_flow_fault = NormalFlowInterlock();
                if (normal_flow_fault) { StatusText(normal_flow_fault); continue; }
                if (P4 & 0x40) { StatusText(21); continue; }
                SaveUser();
                return 2;
            default: continue;
        }
        NormalizeUser();
        NormalFlowRefresh();
    }
}

uchar NormalFlowReady(void)
{
    uchar key;
    uchar fault;
    uchar ticks;
    uchar message;
    bit released = 0;
    NormalFlowHoldStop();
    if (normal_selftest_pending) return 1;
    normal_flow_fault = NormalFlowInterlock();
    if (normal_flow_fault) return 1;
    ProductPreparePulseParams();
    if (!OpenLoopTimingValid()) { StatusText(NF_PULSE_TIMING); return 1; }
    if (!ProductModeCalibrated()) { StatusText(30); return 1; }
    NormalizeUser();
    if (!SetEnergy_left) { StatusText(34); return 1; }
    product_defer_records = 1;
    normal_flow_state = 1;
    ProductSelectionColors();
    normal_flow_fault = 0;
    normal_stop_requested = 0;
    open_loop_fault = 0;
    NormalizeUser();
    ValidateVPParams();
    ProductPreparePulseParams();
    ApplyUserVoltage(); /* User energy never overwrites the engineering curve. */
    CJDQ = JDQ_Open;
    if (!open_loop_simmer_state) OpenLoopSimmerStart();
    read_realtime();
    last_message = 255;
    time_stamp = open_loop_10ms_tick;
    while (1)
    {
        ClockService();
        DS18B20_Service();
        ProductTelemetry(0);
        ticks = (uchar)(open_loop_10ms_tick - time_stamp);
        time_stamp = open_loop_10ms_tick;
        if (session_open) session_ticks += ticks;
        OpenLoopSimmerService();
        fault = NormalFlowInterlock();
        if (!fault && (open_loop_simmer_state == 4 || open_loop_fault))
            fault = normal_flow_fault ? normal_flow_fault : (normal_flow_state == 2 ? NF_SIMMER_RUN : NF_SIMMER);
        if (!fault && normal_flow_fault) fault = normal_flow_fault;
        if (fault)
        {
            normal_flow_fault = fault;
            NormalFlowStop();
            SessionFinish();
            FlushRecords();
            ProductSelectionColors();
            StatusText(fault);
            return 1;
        }
        if (normal_stop_requested || rinterrupt == rinterrupt_Yes)
        {
            rinterrupt = rinterrupt_No;
            key = key_val;
            if (normal_stop_requested || key == 0x0C || key == 0x09)
            {
                NormalFlowHoldStop();
                SessionFinish();
                FlushRecords();
                SaveUser();
                ProductSelectionColors();
                return key == 0x09 ? 4 : 1;
            }
            if (key == 0x0E) AimKey(onf_flag ? 2 : 0);
            if (key <= 3 && !normal_drain_active)
            {
                /* Inhibit new groups before changing multi-byte targets.
                 * Timer0 completes both pulses using its immutable snapshot.
                 */
                normal_parameters_pending = 1;
                AdjustUser(key);
                NormalFlowRefresh();
                if (EnergyDrainPeriods() && (P4 & 0x40)) released = 0;
            }
        }
        if (rinterrupt_ld == rinterrupt_Yes)
        {
            rinterrupt_ld = rinterrupt_No;
            AimKey(aim_key_val);
        }
        if (normal_parameters_pending && !Pulse_time_flag)
        {
            OpenLoopStopPulses();
            SessionFinish();
            normal_flow_state = 1;
            biDischanging = Dischanging_No;
            ApplyUserVoltage();
            normal_parameters_pending = 0;
        }
        if (normal_drain_active && normal_drain_done && !Pulse_time_flag)
        {
            OpenLoopStopPulses();
            /* Keep emitted-count accounting until the next stopped session
             * finish. EEPROM writes here would delay normal light output.
             */
            dust_drain_pending = 0;
            energy_reference[product_mode] = SetEnergy_left;
            ApplyUserVoltage();
            /* Keep pedal authorization: the same held press can start normal
             * groups immediately once charged. Automatic mode-switch drain
             * still finishes with the pedal released, preserving its behavior.
             */
        }
        if (normal_drain_active)
        {
            if ((normal_drain_auto && (P4 & 0x40)) ||
                (!normal_drain_auto && !(P4 & 0x40)))
            {
                OpenLoopStopPulses();
                SessionFinish();
                released = !(P4 & 0x40); /* Incomplete discharge remains due. */
            }
        }
        else if (dust_drain_pending && ProductModeCalibrated())
        {
            if (!(P4 & 0x40) && open_loop_simmer_state == 3)
            {
                fnDischangVolt_OutPut_uiA(0);
                OpenLoopStartDrain(50, 1);
            }
        }
        else if (!(P4 & 0x40))
        {
            released = 1;
            if (open_loop_scheduler_active)
            {
                OpenLoopStopPulses();
                biDischanging = Dischanging_No;
                normal_flow_state = 1;
                SessionFinish();
            }
        }
        else if (released && VP_Volt && !normal_parameters_pending && open_loop_simmer_state == 3 && !open_loop_scheduler_active)
        {
            if (EnergyDrainPeriods())
            {
                fnDischangVolt_OutPut_uiA(0);
                OpenLoopStartDrain(EnergyDrainPeriods(), 0);
            }
            else
            {
                CurPulse = 0;
                session_ticks = 0;
                session_first_total = TotalPulse_U;
                session_first_pulses = product_actual_pulses;
                time_stamp = open_loop_10ms_tick;
                session_energy = SetEnergy_left;
                session_frequency = SetFrequency;
                session_open = 1;
                energy_reference[product_mode] = SetEnergy_left;
                normal_flow_state = 2;
                biDischanging = Dischanging_Yes;
                OpenLoopStartPulses();
            }
        }
        if (normal_drain_active) message = 35;
        else if (!released) message = 21;
        else if (!ProductModeCalibrated()) message = 30;
        else if (!VP_Volt) message = 34;
        else if (open_loop_simmer_state != 3) message = 22;
        else if (P4 & 0x40) message = 25;
        else if (!(P6 & 0x10) && !Pulse_time_flag) message = 23;
        else message = 24;
        StatusText(message);
    }
}

void NormalFlowHistory(void)
{
    uchar row;
    uchar slot;
    uchar i;
    uchar checksum;
    NormalFlowStop();
    SessionFinish();
    fnShowwork_info_benci();
    for (row = 1; row <= 10; row++)
    {
        fnShowwork_info_lishiqingchu(row);
        if (row > history_count) continue;
        slot = history_next >= row ? history_next - row : history_next + NF_HISTORY_SLOTS - row;
        history_address = NF_HISTORY_BASE + (uint)slot * NF_HISTORY_SIZE;
        read_data(0xA0, history_address, history_record, NF_HISTORY_SIZE);
        checksum = 0;
        for (i = 0; i < 30; i++) checksum ^= history_record[i];
        if (history_record[31] != 0xA5 || checksum != history_record[30]) continue;
        for (i = 0; i < 15; i++) work_info_read[i] = history_record[i];
        fnShowwork_info_lishi(row);
    }
    change_picture(0x03);
}
