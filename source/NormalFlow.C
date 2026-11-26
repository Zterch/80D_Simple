#include "include\includes.h"

volatile bit normal_flow_active = 0;
volatile uchar normal_flow_fault = 0;
volatile uchar normal_flow_state = 0;
volatile bit normal_stop_requested = 0;
static uchar last_message = 255;
static uchar history_next;
static uchar history_count;
static uchar clock_bcd[6];
static uint idata history_address;
static uchar xdata history_record[NF_HISTORY_SIZE];
static uchar session_energy;
static bit session_open;
static ulong session_ticks;
static ulong session_first_total;
static uchar time_stamp;

static uint UserVoltage(void)
{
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
}

static ulong ReadLong(uint address)
{
    uchar i;
    ulong value = 0;
    for (i = 0; i < 4; i++) value = (value << 8) | ReadByte(address + i);
    if (value == 0xFFFFFFFFUL) value = 0;
    return value;
}

static void WriteLong(uint address, ulong value)
{
    uchar i;
    for (i = 0; i < 4; i++)
        WriteByte(address + i, (uchar)(value >> (24 - i * 8)));
}

static uchar EnergyMaximum(void)
{
    uint limit;
    if (SetFrequency < 3) SetFrequency = 3;
    if (SetFrequency > 60) SetFrequency = 60;
    limit = maxShowPower / SetFrequency; /* Existing 90 W nominal setting cap. */
    if (limit > maxEner) limit = maxEner;
    if (limit < minEner) limit = minEner;
    return (uchar)limit;
}

static void NormalizeUser(void)
{
    if (SetEnergy_left < minEner) SetEnergy_left = minEner;
    if (SetEnergy_left > EnergyMaximum()) SetEnergy_left = EnergyMaximum();
    SetEnergy_right = 0;
    SetFrequency_right = 0;
    CYR_B = YR_Close;
    Select_Laser = ALight;
    CA = 1;
    CB = 0;
}

/* No delays, cached inputs, local variables, UI, EEPROM or motor/ADC calls.
 * This same predicate is called from the foreground and pulse interrupts.
 * A-only wiring: unused B inputs do not participate.
 */
uchar NormalFlowInterlock(void)
{
    if (MB_ST_YC && ((P4 & 0x03) != 0x02)) return NF_WATER_TEMP;
    if (MB_SLQSL_AB && !(P5 & 0x10)) return NF_WATER_FLOW;
    if (MB_SDY_AB && (P6 & 0x08)) return NF_POWER;
    if (MB_SLS && !(P4 & 0x20)) return NF_DOOR;
    if (MB_SGX && (P4 & 0x10)) return NF_FIBER;
    if (MB_SYM && !(P5 & 0x08)) return NF_WATER_LEVEL;
    if (P4 & 0x80) return NF_RIGHT_PEDAL;
    return NF_OK;
}

void NormalFlowStop(void)
{
    OpenLoopStopPulses();
    OpenLoopSimmerOff();
    fnDischangVolt_OutPut_uiA(0);
    fnDischangVolt_OutPut_uiB(0);
    CWGZ = GZ_Close;
    biDischanging = Dischanging_No;
    normal_flow_state = 0;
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
        case NF_WATER_TEMP: text = "WATER TEMP"; break;
        case NF_WATER_FLOW: text = "WATER FLOW"; break;
        case NF_POWER: text = "POWER FAULT"; break;
        case NF_DOOR: text = "CLOSE DOOR"; break;
        case NF_FIBER: text = "INSERT FIBER"; break;
        case NF_WATER_LEVEL: text = "WATER LEVEL"; break;
        case NF_SIMMER: text = "SIMMER FAULT"; break;
        case NF_RIGHT_PEDAL: text = "RIGHT DISABLED"; break;
        case 20: text = "STANDBY"; break;
        case 21: text = "RELEASE PEDAL"; break;
        case 22: text = "WAIT SIMMER"; break;
        case 23: text = "WAIT CHARGE"; break;
        case 24: text = "READY"; break;
        case 25: text = "WORKING"; break;
        case 26: text = "B DISABLED"; break;
        case 27: text = "USE MODE PW"; break;
        case 29: text = "SERVICE DUE"; break;
        case 30: text = "CAL REQUIRED"; break;
        default: text = "ZERO VOLTAGE"; break;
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

static void SessionFinish(void)
{
    uchar i;
    uchar checksum = 0;
    ulong energy;
    ulong groups;
    uint elapsed_minutes10;
    if (!session_open) return;
    session_open = 0;
    groups = TotalPulse_U - session_first_total;
    if (!groups) { ProductRecord(0, SetFrequency); return; }
    energy = groups * session_energy;
    TotalPulse_benci += groups;
    TotalJoule_benci += energy;
    TotalJoule_benci_1 = TotalJoule_benci / 10UL;
    TotalJoule_U += energy; /* Nominal setting total, never measured energy. */
    Totalminutes_benci += (float)groups / SetFrequency / 6.0;
    ProductRecord(groups, SetFrequency);
    WriteLong(Address_TP_U_HH, TotalPulse_U);
    WriteLong(Address_TJ_U_HH, TotalJoule_U);
    for (i = 0; i < NF_HISTORY_SIZE; i++) history_record[i] = 0;
    for (i = 0; i < 6; i++) history_record[i] = clock_bcd[i];
    history_record[6] = (uchar)(groups >> 16);
    history_record[7] = (uchar)(groups >> 8);
    history_record[8] = (uchar)groups;
    history_record[9] = (uchar)(energy >> 16);
    history_record[10] = (uchar)(energy >> 8);
    history_record[11] = (uchar)energy;
    elapsed_minutes10 = (uint)(groups / ((ulong)SetFrequency * 6UL));
    history_record[12] = (uchar)(elapsed_minutes10 >> 8);
    history_record[13] = (uchar)elapsed_minutes10;
    history_record[15] = SetFrequency;
    history_record[16] = session_energy;
    history_record[17] = double_pluse_flag;
    for (i = 0; i < 30; i++) checksum ^= history_record[i];
    history_record[30] = checksum;
    history_record[31] = 0xA5;
    history_address = NF_HISTORY_BASE + (uint)history_next * NF_HISTORY_SIZE;
    WriteByte(history_address + 31, 0); /* Commit last; ignore incomplete records. */
    for (i = 0; i < 31; i++) WriteByte(history_address + i, history_record[i]);
    WriteByte(history_address + 31, 0xA5);
    history_next++;
    if (history_next >= NF_HISTORY_SLOTS) history_next = 0;
    if (history_count < NF_HISTORY_SLOTS) history_count++;
    WriteByte(NF_HISTORY_META + 2, history_next);
    WriteByte(NF_HISTORY_META + 3, history_count);
}

void NormalFlowInit(void)
{
    uchar i;
    normal_flow_active = 1;
    NormalFlowStop();
    normal_flow_fault = 0;
    biTestDianji = notTestDianji;
    PCA0CPM0 = 0;
    ucMaskByte = ReadByte(Address_ucMaskByte);
    SetFrequency_only = ReadByte(AddressFreq_left);
    if (SetFrequency_only < 3 || SetFrequency_only > 60) SetFrequency_only = 5;
    SetFrequency_double = ReadByte(AddressFreq_left_double);
    if (SetFrequency_double < 3 || SetFrequency_double > 60) SetFrequency_double = 3;
    SetEnergy_left_only = ReadByte(AddressEner_left);
    if (SetEnergy_left_only < minEner || SetEnergy_left_only > maxEner) SetEnergy_left_only = minEner;
    SetEnergy_left_double = ReadByte(AddressEner_left_double);
    if (SetEnergy_left_double < minEner || SetEnergy_left_double > maxEner) SetEnergy_left_double = minEner;
    ProductSelectMode(MODE_FRAGMENT);
    SetFrequency = SetFrequency_only;
    SetEnergy_left = SetEnergy_left_only;
    TotalPulse_U = ReadLong(Address_TP_U_HH);
    TotalJoule_U = ReadLong(Address_TJ_U_HH);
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

uchar NormalFlowStandby(void)
{
    uchar key;
    uchar fault;
    NormalFlowStop();
    SessionFinish();
    normal_stop_requested = 0;
    last_message = 255;
    NormalFlowRefresh();
    while (1)
    {
        ClockService();
        DS18B20_Service();
        ProductTelemetry(0);
        fault = NormalFlowInterlock();
        if (fault) StatusText(fault);
        else if (normal_flow_fault) StatusText(normal_flow_fault);
        else StatusText(!ProductModeCalibrated() ? 30 : (ProductMaintenanceDue() ? 29 : 20));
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
            case 0x00: if (SetFrequency > 3) SetFrequency--; break;
            case 0x01: if (SetFrequency < 60) SetFrequency++; break;
            case 0x02: if (SetEnergy_left > minEner) SetEnergy_left--; break;
            case 0x03: if (SetEnergy_left < EnergyMaximum()) SetEnergy_left++; break;
            case 0x04: case 0x05: case 0x06: case 0x07:
                StatusText(26); continue;
            case 0x08: continue; /* No legacy preset controls on the new main page. */
            case 0x09: return 4; /* User maintenance totals page. */
            case 0x0B: fls_flag = !fls_flag; if (!fls_flag) Pwm_LD(pwm_ld_data); break;
            case 0x0E: AimKey(onf_flag ? 2 : 0); break;
            case 0x18: case 0x19: StatusText(27); continue; /* Use calibrated curve PW. */
            case 0x1A: case 0x1B: case 0x1C:
                SaveUser();
                ProductSelectMode(key == 0x1B ? MODE_POPCORN : (key == 0x1C ? MODE_DUST : MODE_FRAGMENT));
                SetFrequency = double_pluse_flag ? SetFrequency_double : SetFrequency_only;
                SetEnergy_left = double_pluse_flag ? SetEnergy_left_double : SetEnergy_left_only;
                break;
            case 0x0D:
                if (!ProductModeCalibrated()) { StatusText(30); continue; }
                normal_flow_fault = NormalFlowInterlock();
                if (normal_flow_fault) { StatusText(normal_flow_fault); continue; }
                if (P4 & 0x40) { StatusText(21); continue; }
                SaveUser();
                return 2;
            default: continue;
        }
        NormalizeUser();
        normal_flow_fault = 0;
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
    NormalFlowStop();
    normal_flow_fault = NormalFlowInterlock();
    if (normal_flow_fault) return 1;
    if (!ProductModeCalibrated()) { StatusText(30); return 1; }
    normal_flow_state = 1;
    ProductSelectionColors();
    normal_flow_fault = 0;
    normal_stop_requested = 0;
    open_loop_fault = 0;
    NormalizeUser();
    ValidateVPParams();
    ProductPreparePulseParams();
    VP_Volt = UserVoltage(); /* User energy does not overwrite engineering energy. */
    fnDischangVolt_OutPut_uiA(VP_Volt);
    CJDQ = JDQ_Open;
    OpenLoopSimmerStart();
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
            fault = normal_flow_fault ? normal_flow_fault : NF_SIMMER;
        if (!fault && normal_flow_fault) fault = normal_flow_fault;
        if (fault)
        {
            normal_flow_fault = fault;
            NormalFlowStop();
            SessionFinish();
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
                NormalFlowStop();
                SessionFinish();
                ProductSelectionColors();
                return key == 0x09 ? 4 : 1;
            }
            if (key == 0x0E) AimKey(onf_flag ? 2 : 0);
            /* Parameter changes require standby: no live DAC or mode changes. */
        }
        if (rinterrupt_ld == rinterrupt_Yes)
        {
            rinterrupt_ld = rinterrupt_No;
            AimKey(aim_key_val);
        }
        if (!(P4 & 0x40))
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
        else if (released && VP_Volt && open_loop_simmer_state == 3 && !open_loop_scheduler_active)
        {
            CurPulse = 0;
            session_ticks = 0;
            session_first_total = TotalPulse_U;
            time_stamp = open_loop_10ms_tick;
            session_energy = SetEnergy_left;
            session_open = 1;
            normal_flow_state = 2;
            biDischanging = Dischanging_Yes;
            OpenLoopStartPulses();
        }
        if (!released) message = 21;
        else if (!VP_Volt) message = 28;
        else if (open_loop_simmer_state != 3) message = 22;
        else if (!(P6 & 0x10) && !Pulse_time_flag) message = 23;
        else if (P4 & 0x40) message = 25;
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
