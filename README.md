# UART Bootloader for ATmega328PB

Custom in-field firmware update path over USART0: packet framing, length checks, CRC-16-CCITT, SPM flash programming inside the NRWW bootloader section, and a watchdog timeout in the bootloader loop for fail-safe recovery if communication stalls.

## Memory layout

| Region        | Flash byte range   | Size   |
|---------------|--------------------|--------|
| Application   | `0x0000` … `0x6FFF` | 28 KiB |
| Bootloader    | `0x7000` … `0x7FFF` | 4 KiB  |

Program **bootloader once** with an ISP/debugWire tool, then use `tools/host_flasher.py` for application updates over UART.

## Fuse / lock bits (summary)

Configure the **BOOTRST** and **BOOTSZ** fuses so that:

- Reset enters the **bootloader** (BOOTRST enabled per datasheet naming for your toolchain).
- **Bootloader size** is **4096 words / 4096 bytes** (check the ATmega328PB fuse table: pick the option that places the boot section at `0x7000` for 32 KiB flash).

Typical USART pins: **PD0 = RXD0**, **PD1 = TXD0** (same as Arduino Uno-style wiring). Default baud in sources: **115200** at **16 MHz** `F_CPU`.

## Serial protocol

All host→device frames:

`0x55 0xAA | CMD | LEN_LO | LEN_HI | PAYLOAD[L] | CRC_LO | CRC_HI`

CRC-16-CCITT over `CMD`, `LEN_LO`, `LEN_HI`, and every payload byte (polynomial `0x1021`, init `0xFFFF`, same update as in `bootloader/crc16.c`).

| CMD | Value | Payload |
|-----|-------|---------|
| INFO | `0x00` | empty |
| ERASE_PAGE | `0x01` | `addr` 16-bit little-endian, page-aligned |
| WRITE_PAGE | `0x02` | `addr` + 128 bytes |
| VERIFY_PAGE | `0x03` | `addr` + 128 bytes |
| GO_APP | `0x04` | empty |

Device replies with the same framing. `0x80` ACK carries one byte (echo of the command). `0x81` NACK carries original command and a reason code (see `protocol.h`).

`WRITE_PAGE` erases the target page internally, programs it, and verifies against the supplied image before ACK.

## Build (avr-gcc)

```text
cd uart_bootloader_atmega328pb
make
```

Outputs:

- `build/bootloader.hex` — program at bootloader address with ISP once.
- `build/application.hex` — flash in-field over UART.

`avr-size` is run automatically; the application must stay within **28 KiB** of flash.

## Host flash

```text
pip install pyserial
python tools/host_flasher.py --port COM5 --hex build/application.hex
```

The flasher writes pages from **high address to low**, scheduling the page at address **0 last** so the reset vector is programmed only after the rest of the image is in place.

## Boot flow

1. On reset, the bootloader initializes UART and the watchdog (8 s window, kicked during waits and flash work).
2. If **no UART activity** is seen for ~2.5 s and the word at application address `0x0000` is not erased (`0xFFFF`), the bootloader jumps to the application.
3. If UART traffic is detected, the bootloader stays in the update loop until `GO_APP` succeeds.

## Notes

- Linker scripts reserve the split explicitly (`linker/app.ld`, `linker/bootloader.ld`). Adjust both and the constants in `bootloader.c` if you change boot section size.
- `application/main.c` includes `enter_bootloader()` (unused in the sample) showing how to branch to `0x7000` after disabling conflicting peripherals; wire this to a button or command handler as needed.
- Production systems often add versioning, signing, encryption, or dual-bank rollback; this tree is a concise reference implementation for bring-up and interviews.
