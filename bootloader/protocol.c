#include "protocol.h"

#include "crc16.h"
#include "uart.h"
#include "watchdog.h"

#include <util/delay.h>

static int16_t read_byte_timeout_ms(uint16_t ms)
{
    while (!uart_rx_available()) {
        watchdog_kick();
        _delay_ms(1);
        if (ms > 0) {
            ms--;
        } else {
            return -1;
        }
    }
    return (int16_t)uart_rx_byte();
}

static uint16_t crc_frame(uint8_t cmd, uint16_t len, const uint8_t *payload)
{
    uint16_t c = 0xFFFF;
    c = crc16_ccitt_update(c, cmd);
    c = crc16_ccitt_update(c, (uint8_t)len);
    c = crc16_ccitt_update(c, (uint8_t)(len >> 8));
    for (uint16_t i = 0; i < len; i++) {
        c = crc16_ccitt_update(c, payload[i]);
    }
    return c;
}

static void send_frame(uint8_t cmd, uint16_t len, const uint8_t *payload)
{
    uint16_t crc = crc_frame(cmd, len, payload);
    uart_tx_byte(PROTO_SOF0);
    uart_tx_byte(PROTO_SOF1);
    uart_tx_byte(cmd);
    uart_tx_byte((uint8_t)len);
    uart_tx_byte((uint8_t)(len >> 8));
    for (uint16_t i = 0; i < len; i++) {
        uart_tx_byte(payload[i]);
    }
    uart_tx_byte((uint8_t)crc);
    uart_tx_byte((uint8_t)(crc >> 8));
}

uint8_t proto_receive_packet(proto_packet_t *out, uint16_t idle_timeout_ms)
{
    for (;;) {
        int16_t b = read_byte_timeout_ms(idle_timeout_ms);
        if (b < 0) {
            return 0;
        }
        if ((uint8_t)b != PROTO_SOF0) {
            continue;
        }
        b = read_byte_timeout_ms(idle_timeout_ms);
        if (b < 0) {
            return 0;
        }
        if ((uint8_t)b != PROTO_SOF1) {
            continue;
        }
        break;
    }

    int16_t cmd = read_byte_timeout_ms(idle_timeout_ms);
    int16_t len_lo = read_byte_timeout_ms(idle_timeout_ms);
    int16_t len_hi = read_byte_timeout_ms(idle_timeout_ms);
    if (cmd < 0 || len_lo < 0 || len_hi < 0) {
        return 0;
    }

    out->cmd = (uint8_t)cmd;
    out->length = (uint16_t)(uint8_t)len_lo | (((uint16_t)(uint8_t)len_hi) << 8);

    if (out->length > PROTO_MAX_PAYLOAD) {
        uint8_t pl[2];
        pl[0] = out->cmd;
        pl[1] = PROTO_NACK_LEN;
        send_frame(PROTO_CMD_NACK, 2, pl);
        return 0;
    }

    for (uint16_t i = 0; i < out->length; i++) {
        int16_t d = read_byte_timeout_ms(idle_timeout_ms);
        if (d < 0) {
            return 0;
        }
        out->payload[i] = (uint8_t)d;
    }

    int16_t crc_lo = read_byte_timeout_ms(idle_timeout_ms);
    int16_t crc_hi = read_byte_timeout_ms(idle_timeout_ms);
    if (crc_lo < 0 || crc_hi < 0) {
        return 0;
    }

    uint16_t rx_crc = (uint16_t)(uint8_t)crc_lo | (((uint16_t)(uint8_t)crc_hi) << 8);
    uint16_t calc = crc_frame(out->cmd, out->length, out->payload);

    if (calc != rx_crc) {
        uint8_t pl[2];
        pl[0] = out->cmd;
        pl[1] = PROTO_NACK_CRC;
        send_frame(PROTO_CMD_NACK, 2, pl);
        return 0;
    }

    return 1;
}

void proto_send_ack(uint8_t echo_cmd)
{
    send_frame(PROTO_CMD_ACK, 1, &echo_cmd);
}

void proto_send_nack(uint8_t echo_cmd, uint8_t reason)
{
    uint8_t pl[2];
    pl[0] = echo_cmd;
    pl[1] = reason;
    send_frame(PROTO_CMD_NACK, 2, pl);
}

void proto_send_info(uint16_t app_start, uint16_t app_end, uint16_t page_size)
{
    uint8_t pl[6];
    pl[0] = (uint8_t)app_start;
    pl[1] = (uint8_t)(app_start >> 8);
    pl[2] = (uint8_t)app_end;
    pl[3] = (uint8_t)(app_end >> 8);
    pl[4] = (uint8_t)page_size;
    pl[5] = (uint8_t)(page_size >> 8);
    send_frame(PROTO_CMD_INFO, 6, pl);
}
