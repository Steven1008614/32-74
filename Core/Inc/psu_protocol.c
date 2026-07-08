#include "psu_protocol.h"
#include "psu_control.h"
#include <stdio.h>
#include <string.h>

#define CMD_SET_VOLTAGE      0x01U
#define CMD_ENABLE           0x02U
#define CMD_READ_STATUS      0x03U
#define CMD_ESTOP            0x04U
#define CMD_SET_CAL_K        0x05U
#define CMD_SET_CAL_B        0x06U

static UART_HandleTypeDef *g_uart;
static uint8_t g_frame[7];
static uint8_t g_index;
static uint8_t g_rx_byte;

static uint8_t crc8_xor(const uint8_t *buf, uint8_t len)
{
    uint8_t crc = 0U;
    uint8_t i;

    for (i = 0U; i < len; ++i)
    {
        crc ^= buf[i];
    }
    return crc;
}

static int16_t frame_i16(void)
{
    return (int16_t)((uint16_t)g_frame[4] << 8 | g_frame[5]);
}

static void send_ack(uint8_t cmd, uint8_t ch, uint8_t status)
{
    uint8_t tx[7];

    tx[0] = 0xAA;
    tx[1] = 0x55;
    tx[2] = (uint8_t)(cmd | 0x80U);
    tx[3] = ch;
    tx[4] = 0x00;
    tx[5] = status;
    tx[6] = crc8_xor(tx, 6U);

    HAL_UART_Transmit(g_uart, tx, sizeof(tx), 50U);
}

static void handle_frame(void)
{
    uint8_t cmd = g_frame[2];
    uint8_t ch = g_frame[3];
    int16_t raw = frame_i16();
    PsuStatus st = PSU_OK;

    if (crc8_xor(g_frame, 6U) != g_frame[6])
    {
        send_ack(cmd, ch, 0xEEU);
        return;
    }

    switch (cmd)
    {
    case CMD_SET_VOLTAGE:
        st = PSU_SetTarget(ch, ((float)raw) / 10.0f);
        send_ack(cmd, ch, (uint8_t)st);
        break;

    case CMD_ENABLE:
        st = PSU_EnableChannel(ch, raw != 0 ? 1U : 0U);
        send_ack(cmd, ch, (uint8_t)st);
        break;

    case CMD_READ_STATUS:
        PSU_ProtocolSendStatus();
        break;

    case CMD_ESTOP:
        PSU_EmergencyStop();
        send_ack(cmd, ch, 0U);
        break;

    case CMD_SET_CAL_K:
        if (PSU_GetState(ch) == 0)
        {
            send_ack(cmd, ch, (uint8_t)PSU_ERR_CHANNEL);
        }
        else
        {
            PSU_SetCalibration(ch, ((float)raw) / 10000.0f, PSU_GetState(ch)->cal_b);
            send_ack(cmd, ch, 0U);
        }
        break;

    case CMD_SET_CAL_B:
        if (PSU_GetState(ch) == 0)
        {
            send_ack(cmd, ch, (uint8_t)PSU_ERR_CHANNEL);
        }
        else
        {
            PSU_SetCalibration(ch, PSU_GetState(ch)->cal_k, ((float)raw) / 10.0f);
            send_ack(cmd, ch, 0U);
        }
        break;

    default:
        send_ack(cmd, ch, 0xEFU);
        break;
    }
}

void PSU_ProtocolInit(UART_HandleTypeDef *huart)
{
    g_uart = huart;
    g_index = 0U;
    HAL_UART_Receive_IT(g_uart, &g_rx_byte, 1U);
}

void PSU_ProtocolRxByte(uint8_t byte)
{
    if (g_index == 0U && byte != 0xAAU) return;
    if (g_index == 1U && byte != 0x55U)
    {
        g_index = 0U;
        return;
    }

    g_frame[g_index++] = byte;
    if (g_index >= sizeof(g_frame))
    {
        g_index = 0U;
        handle_frame();
    }
}

void PSU_ProtocolUartRxCallback(UART_HandleTypeDef *huart)
{
    if (g_uart != 0 && huart->Instance == g_uart->Instance)
    {
        PSU_ProtocolRxByte(g_rx_byte);
        HAL_UART_Receive_IT(g_uart, &g_rx_byte, 1U);
    }
}

void PSU_ProtocolSendStatus(void)
{
    char line[PSU_UART_TX_BUFFER_SIZE];
    uint8_t i;

    for (i = 0U; i < PSU_CHANNEL_COUNT; ++i)
    {
        const PsuChannelState *s = PSU_GetState(i);
        int n = snprintf(line, sizeof(line),
                         "CH%u,T=%.1f,C=%.1f,F=%.2f,EN=%u,FLT=%u\r\n",
                         (unsigned)i,
                         s->target_v,
                         s->output_cmd_v,
                         s->feedback_v,
                         (unsigned)s->enabled,
                         (unsigned)s->fault);
        HAL_UART_Transmit(g_uart, (uint8_t *)line, (uint16_t)n, 100U);
    }
}

/*
 * Put this function body into stm32g4xx_it.c or main.c user-code section.
 *
 * void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
 * {
 *     PSU_ProtocolUartRxCallback(huart);
 * }
 */
