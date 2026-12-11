#include <avr/io.h>              /* MCU register names (UCSR0B, TIMSK0, ADCSRA, etc.) */
#include <avr/wdt.h>             /* Watchdog disable helper used before jumping to app */
#include <avr/pgmspace.h>        /* pgm_read_word_near — read a word from program flash */
#include <util/delay.h>          /* _delay_ms — busy-wait delays for listen window / settle */

#include "uart.h"                /* UART init / RX poll used for host detection */
#include "protocol.h"            /* Packet RX/TX and command/NACK constants */
#include "flash.h"               /* Page erase / write / verify against flash */
#include "watchdog.h"            /* Bootloader watchdog setup and periodic kick */

#ifndef F_CPU
#define F_CPU 16000000UL         /* Default CPU clock: 16 MHz (overridden by Makefile -D) */
#endif

#ifndef UART_BAUD
#define UART_BAUD 115200UL       /* Default UART baud rate (overridden by Makefile -D) */
#endif

/* 32 KiB flash, 4 KiB bootloader at 0x7000..0x7FFF (configure BOOTSZ fuses to match). */
#define APP_FLASH_END 0x6FFFU    /* Last byte address still belonging to the application */
#define BOOTLOADER_START 0x7000U /* First byte of the reserved bootloader region */

/* Return 1 if flash at reset vector looks programmed; 0 if blank (erased = 0xFFFF). */
static uint8_t app_image_looks_valid(void)
{
    uint16_t w0 = pgm_read_word_near(0x0000); /* Read first instruction word at address 0 */
    if (w0 == 0xFFFFU) {         /* Erased flash reads as all ones — no app present */
        return 0;                /* Treat image as invalid so we stay in the bootloader */
    }
    return 1;                    /* Non-blank reset vector → assume an app exists */
}

/* Tear down bootloader peripherals and transfer control to the application at 0x0000. */
static void jump_to_application(void)
{
    wdt_disable();               /* Stop watchdog so it cannot reset while the app starts */
    cli();                       /* Disable global interrupts before changing hardware state */
    UCSR0B = 0;                  /* Disable UART RX/TX so the app can reconfigure UART0 */
    TIMSK0 = 0;                  /* Clear Timer0 interrupt enables left over from startup */
    TIMSK1 = 0;                  /* Clear Timer1 interrupt enables */
    TIMSK2 = 0;                  /* Clear Timer2 interrupt enables */
    ADCSRA = 0;                  /* Disable ADC so the app starts from a known ADC state */
    void (*app_entry)(void) = (void (*)(void))0x0000; /* Function pointer to reset vector */
    app_entry();                 /* Jump into the application (never returns if app runs) */
}

/* Validate that addr is a page-aligned address inside the application flash region. */
static uint8_t page_addr_in_app(uint16_t addr)
{
    if (addr & (FLASH_PAGE_SIZE - 1U)) { /* Non-zero low bits ⇒ not aligned to page size */
        return 0;                /* Reject misaligned addresses to avoid partial-page SPM */
    }
    if (addr > APP_FLASH_END) {  /* Past the last application byte */
        return 0;                /* Reject — would overlap or exceed app space */
    }
    if (addr >= BOOTLOADER_START) { /* Inside the bootloader's own flash region */
        return 0;                /* Never allow host to erase/overwrite the bootloader */
    }
    return 1;                    /* Address is safe: aligned and within app range */
}

/* Dispatch one validated protocol command: INFO / erase / write / verify / go-app. */
static void handle_packet(const proto_packet_t *pkt)
{
    switch (pkt->cmd) {          /* Branch on the command byte from the host frame */
    case PROTO_CMD_INFO:         /* Host asks for memory map / page size */
        if (pkt->length != 0) {  /* INFO takes no payload */
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN); /* Wrong length → NACK */
            return;              /* Stop handling this packet */
        }
        proto_send_info(0x0000, APP_FLASH_END, FLASH_PAGE_SIZE); /* Reply with map */
        break;                   /* Done with INFO */

    case PROTO_CMD_ERASE_PAGE: { /* Host wants one flash page erased */
        if (pkt->length != 2) {  /* Payload must be exactly a 16-bit address */
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN);
            return;
        }
        /* Rebuild little-endian page address from payload[0]=lo, payload[1]=hi */
        uint16_t addr = (uint16_t)pkt->payload[0] | ((uint16_t)pkt->payload[1] << 8);
        if (!page_addr_in_app(addr)) { /* Refuse bootloader / misaligned / OOR addresses */
            proto_send_nack(pkt->cmd, PROTO_NACK_RANGE);
            return;
        }
        flash_erase_application_page(addr); /* SPM page erase for that address */
        proto_send_ack(pkt->cmd); /* Tell host erase succeeded */
        break;
    }

    case PROTO_CMD_WRITE_PAGE: { /* Host sends address + full page of data to program */
        if (pkt->length != (2U + FLASH_PAGE_SIZE)) { /* Must be addr(2) + 128 data bytes */
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN);
            return;
        }
        uint16_t addr = (uint16_t)pkt->payload[0] | ((uint16_t)pkt->payload[1] << 8);
        if (!page_addr_in_app(addr)) {
            proto_send_nack(pkt->cmd, PROTO_NACK_RANGE);
            return;
        }
        flash_write_application_page(addr, &pkt->payload[2]); /* Erase+fill+write page */
        if (!flash_verify_page(addr, &pkt->payload[2])) { /* Read-back compare after SPM */
            proto_send_nack(pkt->cmd, PROTO_NACK_FLASH); /* Hardware write failed */
            return;
        }
        proto_send_ack(pkt->cmd); /* Page programmed and verified */
        break;
    }

    case PROTO_CMD_VERIFY_PAGE: { /* Host asks to compare flash to provided page data */
        if (pkt->length != (2U + FLASH_PAGE_SIZE)) {
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN);
            return;
        }
        uint16_t addr = (uint16_t)pkt->payload[0] | ((uint16_t)pkt->payload[1] << 8);
        if (!page_addr_in_app(addr)) {
            proto_send_nack(pkt->cmd, PROTO_NACK_RANGE);
            return;
        }
        if (!flash_verify_page(addr, &pkt->payload[2])) { /* Mismatch vs host image */
            proto_send_nack(pkt->cmd, PROTO_NACK_FLASH);
            return;
        }
        proto_send_ack(pkt->cmd); /* Flash matches the supplied page */
        break;
    }

    case PROTO_CMD_GO_APP:       /* Host requests jump into the programmed application */
        if (pkt->length != 0) {  /* GO_APP has no payload */
            proto_send_nack(pkt->cmd, PROTO_NACK_LEN);
            return;
        }
        if (!app_image_looks_valid()) { /* Refuse jump if reset vector still blank */
            proto_send_nack(pkt->cmd, PROTO_NACK_FLASH);
            return;
        }
        proto_send_ack(pkt->cmd); /* ACK first so host sees success before we leave UART */
        _delay_ms(5);            /* Short settle so the ACK bytes finish leaving the UART */
        jump_to_application();   /* Transfer control to address 0 (does not return) */
        break;

    default:                     /* Unknown or unsupported command byte */
        proto_send_nack(pkt->cmd, PROTO_NACK_CMD);
        break;
    }
}

/* Bootloader entry: detect host, else auto-run app; otherwise process flash commands. */
int main(void)
{
    watchdog_init_bootloader();  /* Clear WDRF and arm a long watchdog timeout */
    MCUSR &= ~(1 << WDRF);       /* Clear watchdog-reset flag so app does not see a false WDR */
    uart_init(F_CPU, UART_BAUD); /* Bring up UART0 at the agreed baud rate */
    uart_flush_rx();             /* Discard any garbage already sitting in the RX register */

    /* Brief host-detection window: stay in bootloader if traffic arrives. */
    uint16_t boot_listen_ms = 0; /* Counts milliseconds spent waiting for host activity */
    uint8_t stay_in_boot = 0;    /* Set when any UART byte arrives during the window */
    while (boot_listen_ms < 2500U) { /* ~2.5 s listen window after reset */
        watchdog_kick();         /* Pet watchdog during the long wait loop */
        if (uart_rx_available()) { /* Host already talking (e.g. flasher probing) */
            stay_in_boot = 1;    /* Remain in bootloader to accept update commands */
            break;               /* Exit listen window early */
        }
        _delay_ms(1);            /* One-millisecond tick for the listen timer */
        boot_listen_ms++;        /* Advance the listen-window counter */
    }

    if (!stay_in_boot && app_image_looks_valid()) { /* No host and app looks present */
        jump_to_application();   /* Normal boot path: run application immediately */
    }

    proto_packet_t pkt;          /* Buffer for one received command frame */
    for (;;) {                   /* Forever: wait for packets and handle them */
        watchdog_kick();         /* Keep watchdog happy between packets */
        if (!proto_receive_packet(&pkt, 500U)) { /* 500 ms idle timeout; 0 = no full frame */
            continue;            /* Idle / partial / CRC fail — keep listening */
        }
        handle_packet(&pkt);     /* Valid frame received — execute the command */
    }
}
