#!/usr/bin/env python3
"""
Host-side UART flasher for uart_bootloader_atmega328pb.

Requires: pyserial

Example:
  python tools/host_flasher.py --port COM3 --hex build/application.hex
"""

from __future__ import annotations

import argparse
import struct
import sys
import time

try:
    import serial
except ImportError as exc:
    print("Install pyserial: pip install pyserial", file=sys.stderr)
    raise SystemExit(1) from exc

SOF0 = 0x55
SOF1 = 0xAA

CMD_INFO = 0x00
CMD_ERASE_PAGE = 0x01
CMD_WRITE_PAGE = 0x02
CMD_VERIFY_PAGE = 0x03
CMD_GO_APP = 0x04
CMD_ACK = 0x80
CMD_NACK = 0x81

FLASH_PAGE = 128
APP_END = 0x6FFF


def crc16_ccitt(data: bytes, crc: int = 0xFFFF) -> int:
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def frame_packet(cmd: int, payload: bytes) -> bytes:
    body = bytes([cmd, len(payload) & 0xFF, (len(payload) >> 8) & 0xFF]) + payload
    c = crc16_ccitt(body)
    return bytes([SOF0, SOF1]) + body + struct.pack("<H", c)


def parse_ihex(text: str) -> dict[int, int]:
    mem: dict[int, int] = {}
    upper = 0
    for raw in text.splitlines():
        line = raw.strip()
        if not line.startswith(":"):
            continue
        data = bytes.fromhex(line[1:])
        if len(data) < 4:
            continue
        length = data[0]
        addr = int.from_bytes(data[1:3], "big")
        rectype = data[3]
        if len(data) < 4 + length + 1:
            continue
        payload = data[4 : 4 + length]
        if rectype == 0x00:
            base = upper + addr
            for i, b in enumerate(payload):
                mem[base + i] = b
        elif rectype == 0x01:
            break
        elif rectype == 0x02:
            upper = int.from_bytes(payload, "big") << 4
        elif rectype == 0x04:
            upper = int.from_bytes(payload, "big") << 16
        elif rectype in (0x03, 0x05):
            continue
        else:
            continue
    return mem


def read_response(ser: serial.Serial, timeout: float = 2.0) -> tuple[int, bytes]:
    deadline = time.time() + timeout
    buf = bytearray()
    while time.time() < deadline:
        if ser.in_waiting:
            buf.extend(ser.read(ser.in_waiting))
        while len(buf) >= 2 and (buf[0] != SOF0 or buf[1] != SOF1):
            del buf[0]
        if len(buf) >= 5 and buf[0] == SOF0 and buf[1] == SOF1:
            ln = buf[3] | (buf[4] << 8)
            if ln > 512:
                del buf[0]
                continue
            need = 5 + ln + 2
            if len(buf) < need:
                time.sleep(0.005)
                continue
            pkt = bytes(buf[:need])
            del buf[:need]
            body = pkt[2:-2]
            crc_rx = pkt[-2] | (pkt[-1] << 8)
            if crc16_ccitt(body) != crc_rx:
                raise RuntimeError("response CRC mismatch")
            resp_cmd = body[0]
            resp_len = body[1] | (body[2] << 8)
            resp_pl = body[3 : 3 + resp_len]
            return resp_cmd, resp_pl
        else:
            time.sleep(0.005)
    raise TimeoutError("timeout waiting for bootloader response")


def expect_ack(ser: serial.Serial, echo: int) -> None:
    cmd, pl = read_response(ser)
    if cmd == CMD_NACK:
        reason = pl[1] if len(pl) > 1 else 0xFF
        raise RuntimeError(f"NACK (cmd={pl[0]:02x} reason={reason:02x})")
    if cmd != CMD_ACK or pl != bytes([echo]):
        raise RuntimeError(f"unexpected response cmd={cmd:02x} pl={pl!r}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True)
    ap.add_argument("--hex", dest="hexfile", required=True)
    ap.add_argument("--baud", type=int, default=115200)
    args = ap.parse_args()

    with open(args.hexfile, "r", encoding="ascii", errors="ignore") as f:
        mem = parse_ihex(f.read())

    if not mem:
        print("No records parsed from HEX", file=sys.stderr)
        return 2

    max_addr = max(mem)
    if max_addr > APP_END:
        print(f"HEX extends past application region (>{APP_END:#x})", file=sys.stderr)
        return 2

    ser = serial.Serial(args.port, args.baud, timeout=0.1)
    time.sleep(0.2)
    ser.reset_input_buffer()
    ser.reset_output_buffer()

    ser.write(frame_packet(CMD_INFO, b""))
    cmd, pl = read_response(ser, timeout=1.0)
    if cmd != CMD_INFO or len(pl) != 6:
        print(
            "No valid INFO reply — is the bootloader running (BOOTRST fuses, reset)?",
            file=sys.stderr,
        )
        print(f"Got cmd={cmd:02x} payload_len={len(pl)}", file=sys.stderr)
        return 3

    pages = set()
    for a in mem:
        if a > APP_END:
            continue
        pages.add(a & ~(FLASH_PAGE - 1))

    page_list = sorted(pages, reverse=True)
    if 0 in page_list:
        page_list.remove(0)
        page_list.append(0)

    for addr in page_list:
        chunk = bytearray(FLASH_PAGE)
        for i in range(FLASH_PAGE):
            chunk[i] = mem.get(addr + i, 0xFF)

        ser.write(frame_packet(CMD_ERASE_PAGE, struct.pack("<H", addr)))
        expect_ack(ser, CMD_ERASE_PAGE)

        ser.write(frame_packet(CMD_WRITE_PAGE, struct.pack("<H", addr) + bytes(chunk)))
        expect_ack(ser, CMD_WRITE_PAGE)

    ser.write(frame_packet(CMD_GO_APP, b""))
    expect_ack(ser, CMD_GO_APP)
    print("Update complete; device should run application.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
