#include <avr/io.h>
#include <avr/wdt.h>
#include <avr/pgmspace.h>
#include <util/delay.h>

#include "uart.h"
#include "protocol.h"
#include "flash.h"
#include "watchdog.h"

#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#ifndef UART_BAUD
#define UART_BAUD 115200UL
#endif

/* 32 KiB flash, 4 KiB bootloader at 0x7000..0x7FFF (configure BOOTSZ fuses to match). */
#define APP_FLASH_END 0x6FFFU
#define BOOTLOADER_START 0x7000U

static uint8_t app_image_looks_valid(void)
{
    uint16_t w0 = pgm_read_word_near(0x0000);
    if (w0 == 0xFFFFU) {
        return 0;
    }
    return 1;
}

static void jump_to_application(void)
{
    wdt_disable();
    cli();
    UCSR0B = 0;
    TIMSK0 = 0;
    TIMSK1 = 0;
    TIMSK2 = 0;
    ADCSRA = 0;
    void (*app_entry)(void) = (void (*)(void))0x0000;
    app_entry();
}

static uint8_t page_addr_in_app(uint16_t addr)
{
    if (addr & (FLASH_PAGE_SIZE - 1U)) {
        return 0;
    }
    if (addr > APP_FLASH_END) {
        return 0;
    }
    if (addr >= BOOTLOADER_START) {
        return 0;
    }
    return 1;
}

static void handle_packet(const proto_packet_t *pkt)
{
    switch (pkt->cmd) {
    case PROTO_CMD_INFO:
        if (pkt->length != 0) {
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN);
            return;
        }
        proto_send_info(0x0000, APP_FLASH_END, FLASH_PAGE_SIZE);
        break;

    case PROTO_CMD_ERASE_PAGE: {
        if (pkt->length != 2) {
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN);
            return;
        }
        uint16_t addr = (uint16_t)pkt->payload[0] | ((uint16_t)pkt->payload[1] << 8);
        if (!page_addr_in_app(addr)) {
            proto_send_nack(pkt->cmd, PROTO_NACK_RANGE);
            return;
        }
        flash_erase_application_page(addr);
        proto_send_ack(pkt->cmd);
        break;
    }

    case PROTO_CMD_WRITE_PAGE: {
        if (pkt->length != (2U + FLASH_PAGE_SIZE)) {
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN);
            return;
        }
        uint16_t addr = (uint16_t)pkt->payload[0] | ((uint16_t)pkt->payload[1] << 8);
        if (!page_addr_in_app(addr)) {
            proto_send_nack(pkt->cmd, PROTO_NACK_RANGE);
            return;
        }
        flash_write_application_page(addr, &pkt->payload[2]);
        if (!flash_verify_page(addr, &pkt->payload[2])) {
            proto_send_nack(pkt->cmd, PROTO_NACK_FLASH);
            return;
        }
        proto_send_ack(pkt->cmd);
        break;
    }

    case PROTO_CMD_VERIFY_PAGE: {
        if (pkt->length != (2U + FLASH_PAGE_SIZE)) {
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN);
            return;
        }
        uint16_t addr = (uint16_t)pkt->payload[0] | ((uint16_t)pkt->payload[1] << 8);
        if (!page_addr_in_app(addr)) {
            proto_send_nack(pkt->cmd, PROTO_NACK_RANGE);
            return;
        }
        if (!flash_verify_page(addr, &pkt->payload[2])) {
            proto_send_nack(pkt->cmd, PROTO_NACK_FLASH);
            return;
        }
        proto_send_ack(pkt->cmd);
        break;
    }

    case PROTO_CMD_GO_APP:
        if (pkt->length != 0) {
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN);
            return;
        }
        if (!app_image_looks_valid()) {
            proto_send_nack(pkt->cmd, PROTO_NACK_FLASH);
            return;
        }
        proto_send_ack(pkt->cmd);
        _delay_ms(5);
        jump_to_application();
        break;

    default:
        proto_send_nack(pkt->cmd, PROTO_NACK_CMD);
        break;
    }
}

int main(void)
{
    watchdog_init_bootloader();
    MCUSR &= ~(1 << WDRF);
    uart_init(F_CPU, UART_BAUD);
    uart_flush_rx();

    /* Brief host-detection window: stay in bootloader if traffic arrives. */
    uint16_t boot_listen_ms = 0;
    uint8_t stay_in_boot = 0;
    while (boot_listen_ms < 2500U) {
        watchdog_kick();
        if (uart_rx_available()) {
            stay_in_boot = 1;
            break;
        }
        _delay_ms(1);
        boot_listen_ms++;
    }

    if (!stay_in_boot && app_image_looks_valid()) {
        jump_to_application();
    }

    proto_packet_t pkt;
    for (;;) {
        watchdog_kick();
        if (!proto_receive_packet(&pkt, 500U)) {
            continue;
        }
        handle_packet(&pkt);
    }
}
