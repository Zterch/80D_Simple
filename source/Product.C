#include "include\includes.h"

#define PC_DUAL 0x4000
#define PC_MODES 0x4040
#define PC_STATS 0x4080
#define PC_PULSE_MAGIC 0xB525 /* interval is low time, not rising-edge spacing */
#define PC_STATS_MAGIC 0x4C53
#define SERVICE_COUNT 7842
#define SERVICE_LIMIT 7844
#define PC_SINGLE_CAL 0x5000 /* 99 direct slots, one per 50 us first width. */
#define PC_PAIR_CAL 0x6000   /* 64 saved first/second/low-gap combinations. */
#define PC_PAIR_SLOTS 64
#define PC_CAL_SIZE 20

uchar product_mode = MODE_FRAGMENT;
uint xdata double_curve[8];
uint xdata mode_widths[6];
ulong product_total_seconds = 0;
static uint emission_remainder_ms;
ulong product_use_count = 0;
volatile ulong product_actual_pulses = 0;
static ulong boot_emission_ms;
static bit maintenance_added;
static bit stats_loaded;
static uint service_limit_edit;
static bit store_failed;
static volatile uint edit_pending_vp, edit_pending_value;
static volatile bit edit_pending;
volatile uchar product_edit_page = 0;
volatile bit product_edit_dirty = 0;
volatile uint xdata product_edit[8];
static uint xdata cal_work[8];
static uint xdata mode_cal[3][3]; /* K, B, Base, separate from engineering drafts. */
static uchar mode_cal_valid;

static void RefreshCalibrations(void);
static bit SaveCalibration(volatile uint xdata *values, bit paired);

uchar ProductReadByte(uint address)
{
    qushuzu[0] = 0xFF;
    read_data(0xA0, address, qushuzu, 1);
    if (!eeprom_last_ok) store_failed = 1;
    return qushuzu[0];
}

void ProductWriteByte(uint address, uchar value)
{
    uchar attempt;
    for (attempt = 0; attempt < 3; attempt++)
    {
        saveshuzu[0] = value;
        write_data(0xA0, address, saveshuzu, 1);
        if (!eeprom_last_ok) continue;
        qushuzu[0] = ~value;
        read_data(0xA0, address, qushuzu, 1);
        if (eeprom_last_ok && qushuzu[0] == value) return;
    }
    store_failed = 1;
}

static uint ReadWord(uint address)
{
    uint result = (uint)ProductReadByte(address) << 8;
    return result | ProductReadByte(address + 1);
}

static void WriteWord(uint address, uint value)
{
    ProductWriteByte(address, (uchar)(value >> 8));
    ProductWriteByte(address + 1, (uchar)value);
}

ulong ProductReadLong(uint address)
{
    uchar i;
    ulong result = 0;
    for (i = 0; i < 4; i++) result = (result << 8) | ProductReadByte(address + i);
    return result == 0xFFFFFFFFUL ? 0 : result;
}

void ProductWriteLong(uint address, ulong value)
{
    uchar i;
    for (i = 0; i < 4; i++) ProductWriteByte(address + i, (uchar)(value >> (24 - i * 8)));
}

static uint Width(uint value, uint minimum, uint maximum)
{
    if (value < minimum) value = minimum;
    if (value > maximum) value = maximum;
    value = ((value + 25) / 50) * 50;
    return value > maximum ? maximum : value;
}

static void NormalizeDual(void)
{
    if (double_curve[0] < 1 || double_curve[0] > 100) double_curve[0] = 10;
    double_curve[1] = Width(double_curve[1], 50, 4950);
    if (double_curve[2] > 2000) double_curve[2] = 300;
    if (double_curve[3] > 800) double_curve[3] = 400;
    if (double_curve[5] > 500) double_curve[5] = 0;
    double_curve[6] = Width(double_curve[6], 50, 2950);
    double_curve[7] = Width(double_curve[7], 50, 3000);
    double_curve[4] = ProductVoltage(double_curve[0], 1);
}

static void NormalizeModes(void)
{
    uchar i;
    for (i = 0; i < 3; i++) mode_widths[i] = Width(mode_widths[i], 150, 4950);
    mode_widths[3] = Width(mode_widths[3], 50, 4950);
    mode_widths[4] = Width(mode_widths[4], 50, 2950);
    mode_widths[5] = Width(mode_widths[5], 50, 3000);
}

uint ProductVoltage(uint energy, uchar paired)
{
    ulong result;
    if (paired)
        result = (ulong)double_curve[2] * energy / 100UL + double_curve[3] + double_curve[5];
    else result = (ulong)VP_K * energy / 100UL + VP_B + VP_Base;
    return result > 800UL ? 800 : (uint)result;
}

/* Header, words, XOR checksum, commit. Existing single-curve addresses stay
 * at 1000..1009; these new blocks do not overlap history at 12288..15487.
 */
static bit ReadBlock(uint base, uint xdata *values, uchar count)
{
    uchar i;
    uint magic = ReadWord(base);
    uint checksum = magic ^ count;
    uint first;
    if ((magic != 0xB524 && magic != PC_PULSE_MAGIC) ||
        ProductReadByte(base + 3 + count * 2) != 0xA5) return 0;
    for (i = 0; i < count; i++)
    {
        values[i] = ReadWord(base + 2 + i * 2);
        checksum ^= values[i];
    }
    if (ProductReadByte(base + 2 + count * 2) != (uchar)(checksum ^ (checksum >> 8))) return 0;
    if (magic == 0xB524)
    {
        /* Old saved blocks describe rising-edge separation. Convert once on
         * load; the next explicit Save commits the new low-gap version.
         */
        first = values[count == 8 ? 1 : 3];
        values[count - 1] = values[count - 1] > first ? values[count - 1] - first : 50;
    }
    return 1;
}

static bit SaveBlock(uint base, volatile uint xdata *values, uchar count)
{
    uchar i;
    uint checksum = PC_PULSE_MAGIC ^ count;
    ProductWriteByte(base + 3 + count * 2, 0);
    WriteWord(base, PC_PULSE_MAGIC);
    for (i = 0; i < count; i++)
    {
        WriteWord(base + 2 + i * 2, values[i]);
        checksum ^= values[i];
    }
    ProductWriteByte(base + 2 + count * 2, (uchar)(checksum ^ (checksum >> 8)));
    if (!store_failed) ProductWriteByte(base + 3 + count * 2, 0xA5);
    return !store_failed;
}

void ProductInit(void)
{
    double_curve[0] = 10; double_curve[1] = 500;
    double_curve[2] = VP_K; double_curve[3] = VP_B;
    double_curve[4] = 0; double_curve[5] = VP_Base;
    double_curve[6] = 500; double_curve[7] = 1800;
    if (!ReadBlock(PC_DUAL, double_curve, 8))
    {
        double_curve[0] = 10; double_curve[1] = 500; double_curve[2] = VP_K;
        double_curve[3] = VP_B; double_curve[5] = VP_Base;
        double_curve[6] = 500; double_curve[7] = 1800;
    }
    NormalizeDual();
    TotalPulse_U = ProductReadLong(Address_TP_U_HH);
    TotalJoule_U = ProductReadLong(Address_TJ_U_HH);
    if (!ReadBlock(PC_MODES, mode_widths, 6))
    {
        mode_widths[0] = 300; mode_widths[1] = 500; mode_widths[2] = 500;
        mode_widths[3] = 500; mode_widths[4] = 500; mode_widths[5] = 1800;
    }
    NormalizeModes();
    baoyang_jishu = ReadWord(SERVICE_COUNT);
    if (baoyang_jishu == 0xFFFF) baoyang_jishu = 0;
    baoyang_cankao = ReadWord(SERVICE_LIMIT);
    if (baoyang_cankao < 10 || baoyang_cankao > 990) baoyang_cankao = 300;
    if (ReadWord(PC_STATS) == PC_STATS_MAGIC)
    {
        product_total_seconds = ProductReadLong(PC_STATS + 2);
        product_actual_pulses = ProductReadLong(PC_STATS + 10);
    }
    else
    {
        product_total_seconds = 0;
        product_actual_pulses = ProductReadLong(Address_TP_U_HH);
    }
    product_use_count = baoyang_jishu;
    RefreshCalibrations();
}

static bit CalibrationMatch(uint first, uint second, uint gap)
{
    if (!second) return first == mode_widths[0] || first == mode_widths[1];
    return first == mode_widths[3] && second == mode_widths[4] && gap == mode_widths[5];
}

/* Read/search only with outputs stopped. Empty/corrupt pair slots are reusable;
 * a full table never silently overwrites another saved combination.
 */
static uint CalibrationAddress(uint first, uint second, uint gap, bit allocate)
{
    uchar i;
    uint address, empty = 0;
    if (!second) return PC_SINGLE_CAL + (first / 50 - 1) * PC_CAL_SIZE;
    for (i = 0; i < PC_PAIR_SLOTS; i++)
    {
        address = PC_PAIR_CAL + (uint)i * PC_CAL_SIZE;
        if (!ReadBlock(address, cal_work, 8))
        {
            if (!empty) empty = address;
        }
        else if (cal_work[1] == first && cal_work[6] == second && cal_work[7] == gap)
            return address;
    }
    return allocate ? empty : 0;
}

static bit ReadCalibration(uint first, uint second, uint gap)
{
    uint address = CalibrationAddress(first, second, gap, 0);
    if (!address || !ReadBlock(address, cal_work, 8)) return 0;
    return cal_work[1] == first && cal_work[6] == second && cal_work[7] == gap &&
        cal_work[0] >= 1 && cal_work[0] <= 100 && cal_work[2] <= 2000 &&
        cal_work[3] <= 800 && cal_work[5] <= 500;
}

static void RefreshCalibrations(void)
{
    uchar mode;
    mode_cal_valid = 0;
    for (mode = 0; mode < 3; mode++)
    {
        if (!ReadCalibration(mode == MODE_POPCORN ? mode_widths[3] : mode_widths[mode],
             mode == MODE_POPCORN ? mode_widths[4] : 0,
             mode == MODE_POPCORN ? mode_widths[5] : 0)) continue;
        mode_cal[mode][0] = cal_work[2]; mode_cal[mode][1] = cal_work[3];
        mode_cal[mode][2] = cal_work[5];
        mode_cal_valid |= 1 << mode;
    }
}

uint ProductUserVoltage(uint energy)
{
    ulong result;
    if (!(mode_cal_valid & (1 << product_mode))) return 0;
    result = (ulong)mode_cal[product_mode][0] * energy / 100UL +
             mode_cal[product_mode][1] + mode_cal[product_mode][2];
    return result > 800UL ? 800 : (uint)result;
}

bit ProductModeCalibrated(void)
{
    return (mode_cal_valid & (1 << product_mode)) != 0;
}

static bit SaveCalibration(volatile uint xdata *values, bit paired)
{
    uint address;
    if (!CalibrationMatch(values[1], paired ? values[6] : 0, paired ? values[7] : 0)) return 1;
    address = CalibrationAddress(values[1], paired ? values[6] : 0, paired ? values[7] : 0, 1);
    if (!address) { store_failed = 1; return 0; }
    return SaveBlock(address, values, 8);
}

static void SaveStats(void)
{
    ProductWriteLong(PC_STATS + 2, product_total_seconds);
    ProductWriteLong(PC_STATS + 6, product_use_count);
    ProductWriteLong(PC_STATS + 10, product_actual_pulses);
    WriteWord(PC_STATS, PC_STATS_MAGIC);
}

void ProductStatsBoot(void)
{
    if (stats_loaded) return;
    stats_loaded = 1;
    boot_emission_ms = 0;
    maintenance_added = 0;
    product_use_count = baoyang_jishu;
    SaveStats();
}

bit ProductMaintenanceDue(void)
{
    return baoyang_cankao != 0 && baoyang_jishu >= baoyang_cankao;
}

void ProductRecord(ulong groups, uchar frequency)
{
    ulong duration;
    if (!groups || !frequency) { SaveStats(); return; }
    duration = groups / frequency * 1000UL + (groups % frequency) * 1000UL / frequency;
    emission_remainder_ms += (uint)(duration % 1000UL);
    product_total_seconds += duration / 1000UL + emission_remainder_ms / 1000;
    emission_remainder_ms %= 1000;
    if (!maintenance_added) boot_emission_ms += duration;
    if (!maintenance_added && boot_emission_ms >= 300000UL)
    {
        maintenance_added = 1;
        if (baoyang_jishu < 65534) baoyang_jishu++;
        WriteWord(SERVICE_COUNT, baoyang_jishu);
        product_use_count = baoyang_jishu;
    }
    SaveStats();
}

void ProductSelectMode(uchar mode)
{
    if (mode > MODE_POPCORN) return;
    product_mode = mode;
    double_pluse_flag = mode == MODE_POPCORN;
}

void ProductPreparePulseParams(void)
{
    /* Already validated on loading/saving. Do not overwrite engineering VP_PulseW. */
    double_pluse_flag = product_mode == MODE_POPCORN;
    Pulse_time = (uchar)((double_pluse_flag ? mode_widths[3] : mode_widths[product_mode]) / 50);
    Pulse_time2 = (uchar)(mode_widths[4] / 50);
    Pulse_jiange = (uchar)(mode_widths[5] / 50);
}

void ProductEditWord(uint vp, uint value)
{
    if ((product_edit_page == UI_SINGLE_CURVE && vp >= 0x1040 && vp <= 0x1045 && vp != 0x1044) ||
        (product_edit_page == UI_DOUBLE_CURVE && vp >= 0x1080 && vp <= 0x1087 && vp != 0x1084) ||
        (product_edit_page == UI_PROFILES && vp >= 0x10A0 && vp <= 0x10A5))
    {
        /* ISR publishes a whole word; foreground alone edits/validates buffers. */
        edit_pending_vp = vp;
        edit_pending_value = value;
        edit_pending = 1;
    }
}

static void RecallCalibration(uchar page)
{
    if (page != UI_SINGLE_CURVE && page != UI_DOUBLE_CURVE) return;
    product_edit[1] = Width(product_edit[1], 50, 4950);
    if (page == UI_DOUBLE_CURVE)
    {
        product_edit[6] = Width(product_edit[6], 50, 2950);
        product_edit[7] = Width(product_edit[7], 50, 3000);
    }
    if (CalibrationMatch(product_edit[1], page == UI_DOUBLE_CURVE ? product_edit[6] : 0,
         page == UI_DOUBLE_CURVE ? product_edit[7] : 0) &&
        ReadCalibration(product_edit[1], page == UI_DOUBLE_CURVE ? product_edit[6] : 0,
         page == UI_DOUBLE_CURVE ? product_edit[7] : 0))
    {
        product_edit[0] = cal_work[0]; product_edit[2] = cal_work[2];
        product_edit[3] = cal_work[3]; product_edit[5] = cal_work[5];
    }
}

static void ApplyEdit(void)
{
    uint vp, value, base;
    bit serial_enabled;
    if (!edit_pending) return;
    serial_enabled = ES0;
    ES0 = 0;
    vp = edit_pending_vp;
    value = edit_pending_value;
    edit_pending = 0;
    ES0 = serial_enabled;
    base = product_edit_page == UI_SINGLE_CURVE ? 0x1040 :
        (product_edit_page == UI_DOUBLE_CURVE ? 0x1080 : 0x10A0);
    product_edit[vp - base] = value;
    product_edit_dirty = 1;
    /* Only key changes trigger recall; coefficient edits remain editable. */
    if ((product_edit_page == UI_SINGLE_CURVE && vp == 0x1041) ||
        (product_edit_page == UI_DOUBLE_CURVE && (vp == 0x1081 || vp == 0x1086 || vp == 0x1087)))
        RecallCalibration(product_edit_page);
}

static void EditorDisplay(uchar page)
{
    uchar i;
    uint vp = page == UI_SINGLE_CURVE ? 0x1040 : (page == UI_DOUBLE_CURVE ? 0x1080 : 0x10A0);
    uchar count = page == UI_DOUBLE_CURVE ? 8 : 6;
    for (i = 0; i < count; i++) UiWord(vp + i, product_edit[i]);
}

static void EditorValidate(uchar page)
{
    uchar i;
    uint value;
    ulong voltage;
    /* Edit buffers are separate: Back discards unsaved changes. */
    if (page == UI_DOUBLE_CURVE || page == UI_SINGLE_CURVE)
    {
        if (product_edit[0] < 1) product_edit[0] = 1;
        if (product_edit[0] > 100) product_edit[0] = 100;
        product_edit[1] = Width(product_edit[1], 50, 4950);
        if (product_edit[2] > 2000) product_edit[2] = 2000;
        if (product_edit[3] > 800) product_edit[3] = 800;
        if (product_edit[5] > 500) product_edit[5] = 500;
        if (page == UI_DOUBLE_CURVE)
        {
            product_edit[6] = Width(product_edit[6], 50, 2950);
            product_edit[7] = Width(product_edit[7], 50, 3000);
        }
        voltage = (ulong)product_edit[2] * product_edit[0] / 100UL + product_edit[3] + product_edit[5];
        product_edit[4] = voltage > 800UL ? 800 : (uint)voltage;
    }
    else
    {
        for (i = 0; i < 6; i++)
        {
            value = product_edit[i];
            product_edit[i] = Width(value, i < 3 ? 150 : 50,
                                    i < 4 ? 4950 : (i == 4 ? 2950 : 3000));
        }
    }
}

static void SingleEditorSync(void)
{
    VP_Energy = product_edit[0]; VP_PulseW = product_edit[1];
    VP_K = product_edit[2]; VP_B = product_edit[3];
    VP_Volt = product_edit[4]; VP_Base = product_edit[5];
}

void ProductEditor(uchar page, uchar return_page)
{
    uchar i;
    uchar key;
    uchar count;
    uint address;
    bit single_parent = 0;
    if (page != UI_SINGLE_CURVE && page != UI_DOUBLE_CURVE && page != UI_PROFILES && page != UI_SERVICE) return;
    /* No editing while outputs or simmer remain live. */
    OpenLoopStopPulses(); OpenLoopSimmerOff();
    engineering_voltage_pending = 0;
    fnDischangVolt_OutPut_uiA(0); fnDischangVolt_OutPut_uiB(0);
EditorEnter:
    change_picture(page);
    UiText(0x10CF, "", 16);
    if (page == UI_SERVICE)
    {
        service_limit_edit = baoyang_cankao;
        UiWord(0x10C0, baoyang_jishu); UiWord(0x10C1, service_limit_edit);
    }
    else
    {
        count = page == UI_DOUBLE_CURVE ? 8 : 6;
        for (i = 0; i < count; i++) product_edit[i] = page == UI_DOUBLE_CURVE ? double_curve[i] : mode_widths[i];
        if (page == UI_SINGLE_CURVE)
        {
            product_edit[0] = VP_Energy; product_edit[1] = VP_PulseW;
            product_edit[2] = VP_K; product_edit[3] = VP_B;
            product_edit[4] = CalcVPVoltage(); product_edit[5] = VP_Base;
            product_edit[6] = 0; product_edit[7] = 0;
        }
        RecallCalibration(page);
        EditorValidate(page);
        if (page == UI_SINGLE_CURVE) SingleEditorSync();
        EditorDisplay(page);
    }
    product_edit_dirty = 0;
    edit_pending = 0;
    product_edit_page = page;
    while (1)
    {
        ApplyEdit();
        if (product_edit_dirty && page != UI_SERVICE)
        {
            product_edit_dirty = 0;
            UiText(0x10CF, "", 16);
            EditorValidate(page); EditorDisplay(page);
            if (page == UI_SINGLE_CURVE) SingleEditorSync();
        }
        if (rinterrupt != rinterrupt_Yes) continue;
        rinterrupt = rinterrupt_No;
        key = key_val;
        if (page == UI_SINGLE_CURVE)
        {
            if (key == 0x96) key = 0xD1;
            if (key == 0x97) key = 0xD2;
            if (key == 0x98)
            {
                SingleEditorSync();
                single_parent = 1;
                page = UI_DOUBLE_CURVE;
                goto EditorEnter;
            }
        }
        if (key == 0xD1)
        {
            ApplyEdit();
            store_failed = 0;
            if (page == UI_SERVICE)
            {
                WriteWord(SERVICE_LIMIT, service_limit_edit);
                if (!store_failed) baoyang_cankao = service_limit_edit;
            }
            else if (page == UI_SINGLE_CURVE)
            {
                EditorValidate(page); SingleEditorSync();
                /* Legacy single-curve layout remains five words at 1000. */
                address = Addr_VP_Energy;
                for (i = 0; i < 6; i++)
                {
                    if (i == 4) continue;
                    WriteWord(address, product_edit[i]); address += 2;
                }
                if (!store_failed) SaveCalibration(product_edit, 0);
                EditorDisplay(page);
            }
            else
            {
                EditorValidate(page);
                count = page == UI_DOUBLE_CURVE ? 8 : 6;
                SaveBlock(page == UI_DOUBLE_CURVE ? PC_DUAL : PC_MODES, product_edit, count);
                if (page == UI_DOUBLE_CURVE && !store_failed) SaveCalibration(product_edit, 1);
                if (!store_failed)
                    for (i = 0; i < count; i++)
                    {
                        if (page == UI_DOUBLE_CURVE) double_curve[i] = product_edit[i];
                        else mode_widths[i] = product_edit[i];
                    }
                EditorDisplay(page);
            }
            if (!store_failed) RefreshCalibrations();
            UiText(0x10CF, store_failed ? "SAVE FAILED" : "SAVE OK", 16);
            if (page == UI_SINGLE_CURVE) UiText(0x1046, store_failed ? "SAVE FAIL" : "SAVE OK", 10);
        }
        else if (key == 0xD2)
        {
            if (single_parent)
            {
                page = UI_SINGLE_CURVE; single_parent = 0;
                goto EditorEnter;
            }
            break;
        }
        else if (page == UI_SERVICE)
        {
            if (key == 0xD3)
            {
                store_failed = 0;
                WriteWord(SERVICE_COUNT, 0);
                if (!store_failed) { baoyang_jishu = 0; product_use_count = 0; }
                UiText(0x10CF, store_failed ? "SAVE FAILED" : "CLEAR OK", 16);
                UiWord(0x10C0, baoyang_jishu); /* Explicit reset leaves usage/energy totals intact. */
            }
            if (key == 0xD4 || key == 0xD5) UiText(0x10CF, "", 16);
            if (key == 0xD4) service_limit_edit = service_limit_edit <= 10 ? 990 : service_limit_edit - 10;
            if (key == 0xD5) service_limit_edit = service_limit_edit >= 990 ? 10 : service_limit_edit + 10;
            UiWord(0x10C1, service_limit_edit);
        }
    }
    product_edit_page = 0;
    edit_pending = 0;
    change_picture(return_page);
}

void ProductPasswordPage(void)
{
    /* Start a fresh screen-side password entry, not a remembered value. */
    UiLong(0x0010, 0);
    change_picture(UI_PWD);
}

uchar ProductMetrics(uchar return_page)
{
    change_picture(UI_METRICS);
    UiLong(0x3200, product_actual_pulses);
    UiLong(0x3202, TotalJoule_U); /* 0.1 J, nominal */
    UiLong(0x3204, product_total_seconds); /* seconds, cumulative */
    UiLong(0x3206, baoyang_jishu); /* Same persisted count as engineering service. */
    UiWord(0x3208, ProductMaintenanceDue());
    while (1)
    {
        if (rinterrupt != rinterrupt_Yes) continue;
        rinterrupt = rinterrupt_No;
        if (key_val == 0xD6) return UI_PWD;
        if (key_val == 0x20 || key_val == 0xA2) break;
        if (key_val == 0x21) UiText(0x3220, "SERVICE IN ENG", 16);
    }
    change_picture(return_page);
    return return_page;
}
