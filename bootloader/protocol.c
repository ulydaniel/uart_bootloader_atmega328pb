 #include "protocol.h"            /* Frame constants, proto_packet_t, public send helpers */

#include "crc16.h"               /* crc16_ccitt_update for frame integrity */
#include "uart.h"                /* Byte-level UART TX/RX used by framing */
#include "watchdog.h"            /* Kick WDT while waiting for timed UART bytes */

#include <util/delay.h>          /* _delay_ms used by the RX timeout loop */

/* Wait up to ms milliseconds for one UART byte; return byte or -1 on timeout. */
static int16_t read_byte_timeout_ms(uint16_t ms)
{
    while (!uart_rx_available()) { /* No byte yet — keep waiting / counting down */
        watchdog_kick();         /* Pet WDT so long waits do not cause a reset */
        _delay_ms(1);            /* One-millisecond resolution for the timeout budget */
        if (ms > 0) {            /* Still have remaining wait time */
            ms--;                /* Consume one millisecond of the budget */
        } else {
            return -1;           /* Budget exhausted — signal timeout to caller */
        }
    }
    return (int16_t)uart_rx_byte(); /* Byte ready — read and return as non-negative value */
}

/* CRC over cmd + little-endian length + payload (matches host_flasher framing). */
static uint16_t crc_frame(uint8_t cmd, uint16_t len, const uint8_t *payload)
{
    uint16_t c = 0xFFFF;         /* CCITT initial value */
    c = crc16_ccitt_update(c, cmd); /* Include command byte in the CRC */
    c = crc16_ccitt_update(c, (uint8_t)len); /* Length low byte */
    c = crc16_ccitt_update(c, (uint8_t)(len >> 8)); /* Length high byte */
    for (uint16_t i = 0; i < len; i++) { /* Then every payload byte in order */
        c = crc16_ccitt_update(c, payload[i]);
    }
    return c;                    /* Final frame CRC */
}

/* Transmit one complete frame: SOF0 SOF1 CMD LEN_LO LEN_HI [payload...] CRC_LO CRC_HI. */
static void send_frame(uint8_t cmd, uint16_t len, const uint8_t *payload)
{
    uint16_t crc = crc_frame(cmd, len, payload); /* Compute CRC before sending */
    uart_tx_byte(PROTO_SOF0);    /* Start-of-frame byte 0 (sync marker) */
    uart_tx_byte(PROTO_SOF1);    /* Start-of-frame byte 1 (sync marker) */
    uart_tx_byte(cmd);           /* Command / response opcode */
    uart_tx_byte((uint8_t)len);  /* Payload length, little-endian low byte */
    uart_tx_byte((uint8_t)(len >> 8)); /* Payload length high byte */
    for (uint16_t i = 0; i < len; i++) { /* Optional payload body */
        uart_tx_byte(payload[i]);
    }
    uart_tx_byte((uint8_t)crc);  /* CRC low byte */
    uart_tx_byte((uint8_t)(crc >> 8)); /* CRC high byte */
}

/* Receive one validated packet into out; return 1 on success, 0 on timeout/error. */
uint8_t proto_receive_packet(proto_packet_t *out, uint16_t idle_timeout_ms)
{
    for (;;) {                   /* Hunt for the two-byte SOF sync pattern */
        int16_t b = read_byte_timeout_ms(idle_timeout_ms);
        if (b < 0) {             /* Timed out waiting for first SOF byte */
            return 0;
        }
        if ((uint8_t)b != PROTO_SOF0) { /* Not SOF0 — keep scanning stream */
            continue;
        }
        b = read_byte_timeout_ms(idle_timeout_ms); /* Expect SOF1 immediately after */
        if (b < 0) {
            return 0;            /* Timed out after seeing SOF0 alone */
        }
        if ((uint8_t)b != PROTO_SOF1) { /* False start — resume hunting */
            continue;
        }
        break;                   /* SOF0+SOF1 matched — header follows */
    }

    int16_t cmd = read_byte_timeout_ms(idle_timeout_ms); /* Command byte */
    int16_t len_lo = read_byte_timeout_ms(idle_timeout_ms); /* Length low */
    int16_t len_hi = read_byte_timeout_ms(idle_timeout_ms); /* Length high */
    if (cmd < 0 || len_lo < 0 || len_hi < 0) { /* Any header byte timed out */
        return 0;
    }

    out->cmd = (uint8_t)cmd;     /* Store command into caller's packet struct */
    /* Reconstruct little-endian 16-bit length from the two length bytes */
    out->length = (uint16_t)(uint8_t)len_lo | (((uint16_t)(uint8_t)len_hi) << 8);

    if (out->length > PROTO_MAX_PAYLOAD) { /* Length larger than our receive buffer */
        uint8_t pl[2];           /* NACK payload: echoed cmd + reason */
        pl[0] = out->cmd;        /* Echo the offending command */
        pl[1] = PROTO_NACK_LEN;  /* Reason: bad length */
        send_frame(PROTO_CMD_NACK, 2, pl); /* Notify host immediately */
        return 0;                /* Do not try to read an oversized payload */
    }

    for (uint16_t i = 0; i < out->length; i++) { /* Read each declared payload byte */
        int16_t d = read_byte_timeout_ms(idle_timeout_ms);
        if (d < 0) {             /* Mid-payload timeout */
            return 0;
        }
        out->payload[i] = (uint8_t)d; /* Store into packet buffer */
    }

    int16_t crc_lo = read_byte_timeout_ms(idle_timeout_ms); /* Trailer CRC low */
    int16_t crc_hi = read_byte_timeout_ms(idle_timeout_ms); /* Trailer CRC high */
    if (crc_lo < 0 || crc_hi < 0) {
        return 0;                /* Timed out waiting for CRC trailer */
    }

    /* Rebuild received CRC and compute expected CRC over header fields + payload */
    uint16_t rx_crc = (uint16_t)(uint8_t)crc_lo | (((uint16_t)(uint8_t)crc_hi) << 8);
    uint16_t calc = crc_frame(out->cmd, out->length, out->payload);

    if (calc != rx_crc) {        /* Integrity check failed — reject the frame */
        uint8_t pl[2];
        pl[0] = out->cmd;
        pl[1] = PROTO_NACK_CRC;  /* Reason: CRC mismatch */
        send_frame(PROTO_CMD_NACK, 2, pl);
        return 0;
    }

    return 1;                    /* Packet is complete and CRC-valid */
}

/* Send ACK with a 1-byte payload echoing the command that succeeded. */
void proto_send_ack(uint8_t echo_cmd)
{
    send_frame(PROTO_CMD_ACK, 1, &echo_cmd); /* Payload is the echoed command byte */
}

/* Send NACK with echoed command and a reason code. */
void proto_send_nack(uint8_t echo_cmd, uint8_t reason)
{
    uint8_t pl[2];               /* Two-byte NACK payload */
    pl[0] = echo_cmd;            /* Which command failed */
    pl[1] = reason;              /* Why it failed (CRC/LEN/RANGE/FLASH/CMD) */
    send_frame(PROTO_CMD_NACK, 2, pl);
}

/* Reply to INFO with little-endian app_start, app_end, and page_size (6 bytes). */
void proto_send_info(uint16_t app_start, uint16_t app_end, uint16_t page_size)
{
    uint8_t pl[6];               /* Fixed-size INFO payload */
    pl[0] = (uint8_t)app_start;  /* app_start low byte */
    pl[1] = (uint8_t)(app_start >> 8); /* app_start high byte */
    pl[2] = (uint8_t)app_end;    /* app_end low byte */
    pl[3] = (uint8_t)(app_end >> 8); /* app_end high byte */
    pl[4] = (uint8_t)page_size;  /* page_size low byte */
    pl[5] = (uint8_t)(page_size >> 8); /* page_size high byte */
    send_frame(PROTO_CMD_INFO, 6, pl); /* INFO response uses same opcode as request */
}
