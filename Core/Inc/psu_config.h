#ifndef PSU_CONFIG_H
#define PSU_CONFIG_H

#include "stm32g4xx_hal.h"

/* 当前 CubeMX 只开了 DAC1_OUT1 和 DAC1_OUT2，所以先测试 2 路 */
#define PSU_CHANNEL_COUNT        2U

#define PSU_HV_MIN_V             (-150.0f)
#define PSU_HV_MAX_V             (150.0f)

#define PSU_VREF                 (3.300f)
#define PSU_DAC_MAX_CODE         (4095.0f)
#define PSU_ADC_MAX_CODE_16BIT   (65535.0f)

#define PSU_DAC_CTRL_FULL_SCALE_V (3.300f)
#define PSU_HV_FULL_SCALE_V       (150.0f)
#define PSU_ADC_FB_FULL_SCALE_V   (3.000f)

#define PSU_OVERVOLT_MARGIN_V     (3.0f)
#define PSU_RAMP_STEP_V           (0.5f)
#define PSU_CONTROL_PERIOD_MS     (10U)

#define PSU_UART_RX_BUFFER_SIZE   64U
#define PSU_UART_TX_BUFFER_SIZE   96U

#endif