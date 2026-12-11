#ifndef PROTOCOL_H               /* Include guard start */
#define PROTOCOL_H               /* Prevent multiple inclusion */

#include <stdint.h>              /* uint8_t / uint16_t for frame fields */

#define PROTO_SOF0 0x55          /* First sync byte of every UART frame */
#define PROTO_SOF1 0xAA          /* Second sync byte (with SOF0 forms unique marker) */

#define PROTO_CMD_INFO 0x00      /* Query app flash map and page size */
#define PROTO_CMD_ERASE_PAGE 0x01 /* Erase one flash page by address */
#define PROTO_CMD_WRITE_PAGE 0x02 /* Erase+program one flash page */
#define PROTO_CMD_VERIFY_PAGE 0x03 /* Compare flash page to provided data */
#define PROTO_CMD_GO_APP 0x04    /* Jump from bootloader into application */
#define PROTO_CMD_ACK 0x80       /* Positive acknowledgment response */
#define PROTO_CMD_NACK 0x81      /* Negative acknowledgment response */

/* 2-byte page address + one flash page (128 bytes) */
#define PROTO_MAX_PAYLOAD 130    /* Largest legal payload our RX buffer accepts */

#define PROTO_NACK_CRC 0x01      /* NACK reason: CRC did not match */
#define PROTO_NACK_LEN 0x02      /* NACK reason: unexpected payload length */
#define PROTO_NACK_RANGE 0x03    /* NACK reason: address out of app range / unaligned */
#define PROTO_NACK_FLASH 0x04    /* NACK reason: flash verify failed / no valid app */
#define PROTO_NACK_CMD 0x05      /* NACK reason: unknown command */

typedef struct {                 /* One decoded host↔device packet */
    uint8_t cmd;                 /* Command or response opcode */
    uint16_t length;             /* Number of valid bytes in payload[] */
    uint8_t payload[PROTO_MAX_PAYLOAD]; /* Command-specific body */
} proto_packet_t;

uint8_t proto_receive_packet(proto_packet_t *out, uint16_t idle_timeout_ms); /* RX one frame */
void proto_send_ack(uint8_t echo_cmd); /* Send ACK echoing successful command */
void proto_send_nack(uint8_t echo_cmd, uint8_t reason); /* Send NACK with reason */
void proto_send_info(uint16_t app_start, uint16_t app_end, uint16_t page_size); /* INFO reply */

#endif                           /* Include guard end */
