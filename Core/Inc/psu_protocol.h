#ifndef PSU_PROTOCOL_H
#define PSU_PROTOCOL_H

#include "psu_config.h"

/*
 * Binary frame:
 * Byte0  0xAA
 * Byte1  0x55
 * Byte2  CMD
 * Byte3  CH       0~4, or 0xFF for all channels where supported
 * Byte4  DATA_H
 * Byte5  DATA_L
 * Byte6  CRC8     XOR of Byte0~Byte5
 *
 * Voltage command data unit: 0.1 V, signed int16.
 * Example: +75.0 V -> 750 -> 0x02EE; -75.0 V -> -750.
 */
void PSU_ProtocolInit(UART_HandleTypeDef *huart);
void PSU_ProtocolRxByte(uint8_t byte);
void PSU_ProtocolUartRxCallback(UART_HandleTypeDef *huart);
void PSU_ProtocolSendStatus(void);

#endif
