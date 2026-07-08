#ifndef PSU_CONTROL_H
#define PSU_CONTROL_H

#include "psu_config.h"

typedef enum
{
    PSU_OK = 0,
    PSU_ERR_CHANNEL,
    PSU_ERR_RANGE,
    PSU_ERR_DISABLED
} PsuStatus;

typedef struct
{
    float target_v;
    float output_cmd_v;
    float feedback_v;
    float cal_k;
    float cal_b;
    uint8_t enabled;
    uint8_t fault;
} PsuChannelState;

void PSU_Init(void);
void PSU_Task10ms(void);
PsuStatus PSU_SetTarget(uint8_t ch, float voltage_v);
PsuStatus PSU_EnableChannel(uint8_t ch, uint8_t enable);
void PSU_EmergencyStop(void);
void PSU_SetCalibration(uint8_t ch, float k, float b);
const PsuChannelState *PSU_GetState(uint8_t ch);
uint8_t PSU_GetFaultMask(void);

#endif
