#include "include\includes.h"

uchar product_aim_level = 2;
static uchar telemetry_stamp;

void UiWord(uint vp, uint value)
{
    UART0_Senddata(0x5A); UART0_Senddata(0xA5); UART0_Senddata(5);
    UART0_Senddata(0x82); UART0_Senddata((uchar)(vp >> 8)); UART0_Senddata((uchar)vp);
    UART0_Senddata((uchar)(value >> 8)); UART0_Senddata((uchar)value);
}

void UiLong(uint vp, ulong value)
{
    uchar i;
    UART0_Senddata(0x5A); UART0_Senddata(0xA5); UART0_Senddata(7);
    UART0_Senddata(0x82); UART0_Senddata((uchar)(vp >> 8)); UART0_Senddata((uchar)vp);
    for (i = 0; i < 4; i++) UART0_Senddata((uchar)(value >> (24 - i * 8)));
}

void UiText(uint vp, char code *text, uchar bytes)
{
    uchar i;
    UART0_Senddata(0x5A); UART0_Senddata(0xA5); UART0_Senddata(bytes + 3);
    UART0_Senddata(0x82); UART0_Senddata((uchar)(vp >> 8)); UART0_Senddata((uchar)vp);
    for (i = 0; i < bytes; i++)
    {
        if (*text) UART0_Senddata(*text++);
        else UART0_Senddata(' ');
    }
}

void ProductSelectionColors(void)
{
    uchar i;
    for (i = 0; i < 3; i++)
        UiWord(UI_LABEL_SP + (uint)i * 0x20 + 3, product_mode == i ? UI_SELECTED : UI_WHITE);
    UiWord(UI_LABEL_SP + 0x63, normal_flow_state == 0 ? UI_SELECTED : UI_WHITE);
    UiWord(UI_LABEL_SP + 0x83, normal_flow_state != 0 ? UI_SELECTED : UI_WHITE);
    UiWord(0x30A0, product_mode);
    UiWord(0x30A3, normal_flow_state);
}

static void TemperatureDisplay(void)
{
    uchar i;
    uchar text[5];
    uint magnitude;
    bit valid = ds18_valid && ds18_age_ticks < 250;
    for (i = 0; i < 5; i++) text[i] = ' ';
    if (valid)
    {
        magnitude = ds18_temperature10 < 0 ? -ds18_temperature10 : ds18_temperature10;
        text[4] = magnitude % 10 + '0';
        text[3] = '.';
        text[2] = magnitude / 10 % 10 + '0';
        if (magnitude >= 100) text[1] = magnitude / 100 % 10 + '0';
        if (magnitude >= 1000) text[0] = magnitude / 1000 + '0';
        if (ds18_temperature10 < 0) text[magnitude >= 100 ? 0 : 1] = '-';
    }
    else { text[1] = '-'; text[2] = '-'; }
    /* Variable RAM is word addressed. Write three complete words: the five
     * visible ASCII bytes plus one padding byte outside the text length.
     */
    UART0_Senddata(0x5A); UART0_Senddata(0xA5); UART0_Senddata(9);
    UART0_Senddata(0x82); UART0_Senddata(0x31); UART0_Senddata(0x70);
    for (i = 0; i < 5; i++) UART0_Senddata(text[i]);
    UART0_Senddata(' ');
    UiWord(0x30B7, valid);
    UiWord(0x30B4, valid ? (uint)ds18_temperature10 : 0);
}

void ProductMainLabels(void)
{
    /* GBK bytes, independent of source-file encoding. */
    UiText(0x3120, "\xCB\xE9\xBF\xE9\xBB\xAF", 6);
    UiText(0x3130, "\xB7\xDB\xC4\xA9\xBB\xAF", 6);
    UiText(0x3160, "\xB1\xAC\xC3\xD7\xBB\xA8", 6);
    UiText(0x3140, "\xB4\xFD\xBB\xFA", 4);
    UiText(0x3150, "\xD7\xBC\xB1\xB8", 4);
    TemperatureDisplay();
    ProductSelectionColors();
}

void ProductAim(uchar level)
{
    if (level > 4) level = 4;
    product_aim_level = level;
    onf_flag = level == 0;
    pwm_ld_data = (uint)((ulong)level * 55000UL / 4UL);
    Pwm_LD(pwm_ld_data);
    ProductTelemetry(1);
}

void ProductTelemetry(bit force)
{
    uchar i;
    if (!force && (uchar)(open_loop_10ms_tick - telemetry_stamp) < 20) return;
    telemetry_stamp = open_loop_10ms_tick;
    UiWord(0x30A3, normal_flow_state);
    UiWord(0x30B0, (P4 & 0x10) ? 0 : 1); /* raw fiber present, not mask state */
    UiWord(0x30B1, (P6 & 0x02) && CYR_A == YR_Open ? 1 : 0); /* A simmer success */
    UiWord(0x30B2, (P5 & 0x10) ? 1 : 0);
    UiWord(0x30B3, (P4 & 0x03) == 0x02 ? 1 : 0);
    UiWord(0x30B5, (P6 & 0x10) ? 1 : 0);
    UiWord(0x30B6, ProductMaintenanceDue());
    TemperatureDisplay();
    for (i = 0; i < 4; i++) UiWord(0x30C0 + i, i < product_aim_level ? 1 : 0);
}
