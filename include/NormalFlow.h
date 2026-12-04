#ifndef NORMAL_FLOW_H
#define NORMAL_FLOW_H

#define NF_OK           0
#define NF_WATER_TEMP   1
#define NF_WATER_FLOW   2
#define NF_POWER        3
#define NF_DOOR         4
#define NF_FIBER        5
#define NF_WATER_LEVEL  6
#define NF_SIMMER       7
#define NF_RIGHT_PEDAL  8
#define NF_SIMMER_OFF   9
#define NF_SIMMER_RUN  10
#define NF_TEMP_HIGH   11
#define NF_TEMP_SENSOR 12
#define NF_PULSE_TIMING 13

/* Dedicated normal-flow history, outside legacy history and VP=1000..1009. */
#define NF_HISTORY_META 12272
#define NF_HISTORY_BASE 12288
#define NF_HISTORY_SLOTS 100
#define NF_HISTORY_SIZE 32

extern volatile bit normal_flow_active;
extern volatile uchar normal_flow_fault;
extern volatile uchar normal_flow_state; /* 0 standby, 1 prepare, 2 pedal run */
extern volatile bit normal_stop_requested;
extern bit normal_selftest_pending;
extern volatile bit normal_parameters_pending;
extern volatile bit normal_drain_active;
extern volatile uchar normal_drain_emitted;
extern volatile bit normal_drain_auto;
extern volatile bit normal_drain_done;
extern volatile uint xdata normal_applied[8];
void OpenLoopStartDrain(uchar periods, bit automatic);
void NormalFlowHoldStop(void);
void NormalFlowMetricsService(void);
bit OpenLoopTimingValid(void);
void NormalFlowInit(void);
uchar NormalFlowStandby(void);
uchar NormalFlowReady(void);
uchar NormalFlowInterlock(void);
void NormalFlowStop(void);
void NormalFlowRefresh(void);
void NormalFlowHistory(void);
void ScreenRxByte(uchar value);
extern volatile uchar aim_key_val;
extern volatile uchar screen_clock_bcd[6];

#endif
