#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

#define PROTO_SOF0 0x55
#define PROTO_SOF1 0xAA

#define PROTO_CMD_INFO 0x00
#define PROTO_CMD_ERASE_PAGE 0x01
#define PROTO_CMD_WRITE_PAGE 0x02
#define PROTO_CMD_VERIFY_PAGE 0x03
#define PROTO_CMD_GO_APP 0x04
#define PROTO_CMD_ACK 0x80
#define PROTO_CMD_NACK 0x81

/* 2-byte page address + one flash page (128 bytes) */
#define PROTO_MAX_PAYLOAD 130

#define PROTO_NACK_CRC 0x01
#define PROTO_NACK_LEN 0x02
#define PROTO_NACK_RANGE 0x03
#define PROTO_NACK_FLASH 0x04
#define PROTO_NACK_CMD 0x05

typedef struct {
    uint8_t cmd;
    uint16_t length;
    uint8_t payload[PROTO_MAX_PAYLOAD];
} proto_packet_t;

uint8_t proto_receive_packet(proto_packet_t *out, uint16_t idle_timeout_ms);
void proto_send_ack(uint8_t echo_cmd);
void proto_send_nack(uint8_t echo_cmd, uint8_t reason);
void proto_send_info(uint16_t app_start, uint16_t app_end, uint16_t page_size);

#endif
