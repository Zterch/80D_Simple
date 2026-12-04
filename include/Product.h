#ifndef PRODUCT_H
#define PRODUCT_H

#define UI_PWD 0
#define UI_MAIN 15
#define UI_METRICS 5
#define UI_MENU 7
#define UI_SINGLE_CURVE 11
#define UI_DOUBLE_CURVE 12
#define UI_PROFILES 13
#define UI_SERVICE 14
#define UI_KEY 0x3000
#define UI_AIM_KEY 0x3001
#define UI_POWER 0x3010
#define UI_HZ 0x3020
#define UI_ENERGY 0x3030
#define UI_STATUS 0x3080
#define UI_LABEL_SP 0x9000
#define UI_WHITE 0xFFFF
#define UI_SELECTED 0x07E0
#define MODE_FRAGMENT 0
#define MODE_DUST 1
#define MODE_POPCORN 2

extern uchar product_mode;
/* energy, first width, K, B, computed voltage, base, second width, rising spacing */
extern uint xdata double_curve[8];
extern uchar double_curve_frequency;
extern uchar single_curve_frequency;
/* fragmentation, dust, cutting(reserved), double first, second, rising spacing(us) */
extern uint xdata mode_widths[6];
extern ulong product_total_seconds;
extern ulong product_use_count;
extern volatile ulong product_actual_pulses;
extern uchar product_aim_level;
extern volatile uchar product_edit_page;
extern volatile bit product_edit_dirty;
extern volatile uint xdata product_edit[8];

uchar EngineeringToggleMask(uchar key);
void EngineeringSelectPulseMode(void);
void EngineeringEndTest(void);
void ProductInit(void);
void ProductStatsBoot(void);
void ProductRecord(ulong groups, uchar frequency);
extern bit product_defer_records;
void ProductFlushRecords(void);
void ProductSelectMode(uchar mode);
void ProductPreparePulseParams(void);
uint ProductVoltage(uint energy, uchar paired);
uint ProductUserVoltage(uint energy);
bit ProductModeCalibrated(void);
void ProductEditWord(uint vp, uint value);
void ProductEditor(uchar page, uchar return_page);
uchar ProductMetrics(uchar return_page);
void ProductPasswordPage(void);
bit ProductMaintenanceDue(void);
void ProductMainLabels(void);
void ProductSelectionColors(void);
void ProductAim(uchar level);
void ProductTelemetry(bit force);
void UiWord(uint vp, uint value);
void UiLong(uint vp, ulong value);
void UiText(uint vp, char code *text, uchar bytes);
uchar ProductReadByte(uint address);
void ProductWriteByte(uint address, uchar value);
ulong ProductReadLong(uint address);
void ProductWriteLong(uint address, ulong value);

#endif
