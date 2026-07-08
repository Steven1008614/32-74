#include "psu_control.h"
#include <math.h>

/*
 * 当前 CubeMX 只初始化了 DAC1：
 * MX_DAC1_Init();
 *
 * 所以这里只使用 hdac1，不再引用 hdac2、hdac3、hdac4。
 */
extern DAC_HandleTypeDef hdac1;
extern ADC_HandleTypeDef hadc1;

typedef struct
{
    DAC_HandleTypeDef *hdac;
    uint32_t dac_channel;
    uint32_t adc_channel;
    int8_t polarity;
} PsuHwMap;

/*
 * 当前先测试 2 路：
 * CH0 -> DAC1_OUT1
 * CH1 -> DAC1_OUT2
 *
 * ADC_CHANNEL_1 / ADC_CHANNEL_2 要和你 CubeMX 里 ADC1 选择的 IN1 / IN2 对应。
 */
static const PsuHwMap g_hw[PSU_CHANNEL_COUNT] =
{
    { &hdac1, DAC_CHANNEL_1, ADC_CHANNEL_1, +1 },
    { &hdac1, DAC_CHANNEL_2, ADC_CHANNEL_2, +1 }
};

static PsuChannelState g_ch[PSU_CHANNEL_COUNT];
static uint8_t g_fault_mask;

static float clampf_local(float x, float lo, float hi)
{
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

static uint32_t voltage_to_dac_code(uint8_t ch, float hv_v)
{
    float abs_hv;
    float ctrl_v;
    uint32_t code;

    (void)ch;

    abs_hv = fabsf(hv_v);
    abs_hv = clampf_local(abs_hv, 0.0f, PSU_HV_FULL_SCALE_V);

    ctrl_v = abs_hv / PSU_HV_FULL_SCALE_V * PSU_DAC_CTRL_FULL_SCALE_V;

    code = (uint32_t)((ctrl_v / PSU_VREF * PSU_DAC_MAX_CODE) + 0.5f);

    if (code > 4095U)
    {
        code = 4095U;
    }

    return code;
}

static float adc_code_to_voltage(uint8_t ch, uint32_t adc_code)
{
    float adc_v;
    float hv_abs;
    float hv;

    adc_v = ((float)adc_code / PSU_ADC_MAX_CODE_16BIT) * PSU_VREF;
    hv_abs = adc_v / PSU_ADC_FB_FULL_SCALE_V * PSU_HV_FULL_SCALE_V;
    hv = hv_abs * (float)g_hw[ch].polarity;

    return hv * g_ch[ch].cal_k + g_ch[ch].cal_b;
}

static uint32_t read_adc_oversampled(uint8_t ch)
{
    ADC_ChannelConfTypeDef sConfig = {0};
    uint32_t sum = 0U;
    uint32_t i;

    sConfig.Channel = g_hw[ch].adc_channel;
    sConfig.Rank = ADC_REGULAR_RANK_1;
    sConfig.SamplingTime = ADC_SAMPLETIME_247CYCLES_5;
    sConfig.SingleDiff = ADC_SINGLE_ENDED;
    sConfig.OffsetNumber = ADC_OFFSET_NONE;
    sConfig.Offset = 0;

    if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
    {
        return 0U;
    }

    for (i = 0U; i < 16U; ++i)
    {
        HAL_ADC_Start(&hadc1);

        if (HAL_ADC_PollForConversion(&hadc1, 5U) == HAL_OK)
        {
            sum += HAL_ADC_GetValue(&hadc1);
        }

        HAL_ADC_Stop(&hadc1);
    }

    /*
     * ADC 原始值是 12 位，左移 4 位近似变成 16 位量程。
     */
    return (sum / 16U) << 4;
}

static void write_dac(uint8_t ch, float hv_v)
{
    uint32_t code;

    code = voltage_to_dac_code(ch, hv_v);
    HAL_DAC_SetValue(g_hw[ch].hdac, g_hw[ch].dac_channel, DAC_ALIGN_12B_R, code);
}

void PSU_Init(void)
{
    uint8_t i;

    g_fault_mask = 0U;

    for (i = 0U; i < PSU_CHANNEL_COUNT; ++i)
    {
        g_ch[i].target_v = 0.0f;
        g_ch[i].output_cmd_v = 0.0f;
        g_ch[i].feedback_v = 0.0f;
        g_ch[i].cal_k = 1.0f;
        g_ch[i].cal_b = 0.0f;
        g_ch[i].enabled = 0U;
        g_ch[i].fault = 0U;

        HAL_DAC_Start(g_hw[i].hdac, g_hw[i].dac_channel);
        write_dac(i, 0.0f);
    }
}

void PSU_Task10ms(void)
{
    uint8_t i;

    for (i = 0U; i < PSU_CHANNEL_COUNT; ++i)
    {
        float err;

        g_ch[i].feedback_v = adc_code_to_voltage(i, read_adc_oversampled(i));

        if (fabsf(g_ch[i].feedback_v) > (PSU_HV_FULL_SCALE_V + PSU_OVERVOLT_MARGIN_V))
        {
            g_ch[i].fault = 1U;
            g_fault_mask |= (uint8_t)(1U << i);
            g_ch[i].enabled = 0U;
            g_ch[i].target_v = 0.0f;
        }

        if (g_ch[i].enabled == 0U || g_ch[i].fault != 0U)
        {
            g_ch[i].target_v = 0.0f;
        }

        err = g_ch[i].target_v - g_ch[i].output_cmd_v;

        if (err > PSU_RAMP_STEP_V)
        {
            g_ch[i].output_cmd_v += PSU_RAMP_STEP_V;
        }
        else if (err < -PSU_RAMP_STEP_V)
        {
            g_ch[i].output_cmd_v -= PSU_RAMP_STEP_V;
        }
        else
        {
            g_ch[i].output_cmd_v = g_ch[i].target_v;
        }

        write_dac(i, g_ch[i].output_cmd_v);
    }
}

PsuStatus PSU_SetTarget(uint8_t ch, float voltage_v)
{
    if (ch >= PSU_CHANNEL_COUNT)
    {
        return PSU_ERR_CHANNEL;
    }

    if (voltage_v < PSU_HV_MIN_V || voltage_v > PSU_HV_MAX_V)
    {
        return PSU_ERR_RANGE;
    }

    if (g_hw[ch].polarity > 0 && voltage_v < 0.0f)
    {
        return PSU_ERR_RANGE;
    }

    if (g_hw[ch].polarity < 0 && voltage_v > 0.0f)
    {
        return PSU_ERR_RANGE;
    }

    if (g_ch[ch].enabled == 0U)
    {
        return PSU_ERR_DISABLED;
    }

    g_ch[ch].target_v = voltage_v;
    return PSU_OK;
}

PsuStatus PSU_EnableChannel(uint8_t ch, uint8_t enable)
{
    if (ch >= PSU_CHANNEL_COUNT)
    {
        return PSU_ERR_CHANNEL;
    }

    if (enable != 0U)
    {
        g_ch[ch].fault = 0U;
        g_fault_mask &= (uint8_t)~(1U << ch);
        g_ch[ch].enabled = 1U;
    }
    else
    {
        g_ch[ch].enabled = 0U;
        g_ch[ch].target_v = 0.0f;
    }

    return PSU_OK;
}

void PSU_EmergencyStop(void)
{
    uint8_t i;

    for (i = 0U; i < PSU_CHANNEL_COUNT; ++i)
    {
        g_ch[i].enabled = 0U;
        g_ch[i].target_v = 0.0f;
        g_ch[i].output_cmd_v = 0.0f;
        write_dac(i, 0.0f);
    }
}

void PSU_SetCalibration(uint8_t ch, float k, float b)
{
    if (ch >= PSU_CHANNEL_COUNT)
    {
        return;
    }

    g_ch[ch].cal_k = k;
    g_ch[ch].cal_b = b;
}

const PsuChannelState *PSU_GetState(uint8_t ch)
{
    if (ch >= PSU_CHANNEL_COUNT)
    {
        return 0;
    }

    return &g_ch[ch];
}

uint8_t PSU_GetFaultMask(void)
{
    return g_fault_mask;
}