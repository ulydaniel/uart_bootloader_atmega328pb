#!/usr/bin/env python3
"""
Host-side UART flasher for uart_bootloader_atmega328pb.

Requires: pyserial

Example:
  python tools/host_flasher.py --port COM3 --hex build/application.hex
"""

from __future__ import annotations  # Allow modern type hints (dict[int, int], etc.) on older Python

import argparse  # Parse --port / --hex / --baud from the command line
import struct    # Pack little-endian uint16 addresses into frame payloads
import sys       # stderr printing and process exit codes
import time      # Sleeps and absolute timeouts while waiting for responses

try:
    import serial  # pyserial: open the host COM/tty port
except ImportError as exc:
    print("Install pyserial: pip install pyserial", file=sys.stderr)  # Tell user how to fix
    raise SystemExit(1) from exc  # Exit nonzero if the dependency is missing

SOF0 = 0x55  # First sync byte — must match PROTO_SOF0 on the device
SOF1 = 0xAA  # Second sync byte — must match PROTO_SOF1 on the device

CMD_INFO = 0x00         # Request memory-map / page-size info
CMD_ERASE_PAGE = 0x01   # Erase one flash page
CMD_WRITE_PAGE = 0x02   # Program one flash page
CMD_VERIFY_PAGE = 0x03  # Optional verify (defined; not used in main flow)
CMD_GO_APP = 0x04       # Ask bootloader to jump to the application
CMD_ACK = 0x80          # Positive response opcode from device
CMD_NACK = 0x81         # Negative response opcode from device

FLASH_PAGE = 128  # Bytes per SPM page on ATmega328PB
APP_END = 0x6FFF  # Last legal application flash address


def crc16_ccitt(data: bytes, crc: int = 0xFFFF) -> int:
    """CRC-16-CCITT matching the MCU implementation (poly 0x1021, init 0xFFFF)."""
    for b in data:  # Fold each input byte into the running CRC
        crc ^= b << 8  # Mix byte into the high half
        for _ in range(8):  # Process 8 bits
            if crc & 0x8000:  # MSB set → XOR with polynomial after shift
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF  # Mask to keep a 16-bit value in Python ints
    return crc


def frame_packet(cmd: int, payload: bytes) -> bytes:
    """Build a full wire frame: SOF + cmd + len + payload + CRC."""
    # Body covered by CRC is cmd, little-endian length, then payload (no SOF in CRC)
    body = bytes([cmd, len(payload) & 0xFF, (len(payload) >> 8) & 0xFF]) + payload
    c = crc16_ccitt(body)  # Same CRC algorithm as firmware
    return bytes([SOF0, SOF1]) + body + struct.pack("<H", c)  # Append little-endian CRC


def parse_ihex(text: str) -> dict[int, int]:
    """Parse Intel HEX text into {byte_address: value} sparse memory map."""
    mem: dict[int, int] = {}  # Sparse dict of programmed bytes
    upper = 0  # Extended address offset from type-02 / type-04 records
    for raw in text.splitlines():  # Process one HEX line at a time
        line = raw.strip()
        if not line.startswith(":"):  # Intel HEX lines always start with ':'
            continue
        data = bytes.fromhex(line[1:])  # Decode hex digits after the colon
        if len(data) < 4:  # Need at least len, addr(2), type
            continue
        length = data[0]  # Number of data bytes in this record
        addr = int.from_bytes(data[1:3], "big")  # 16-bit offset within current segment
        rectype = data[3]  # Record type code
        if len(data) < 4 + length + 1:  # Truncated line (missing data or checksum)
            continue
        payload = data[4 : 4 + length]  # Data field (checksum byte follows; ignored here)
        if rectype == 0x00:  # Data record — store bytes into the sparse map
            base = upper + addr
            for i, b in enumerate(payload):
                mem[base + i] = b
        elif rectype == 0x01:  # End-of-file — stop parsing
            break
        elif rectype == 0x02:  # Extended segment address (<< 4)
            upper = int.from_bytes(payload, "big") << 4
        elif rectype == 0x04:  # Extended linear address (<< 16)
            upper = int.from_bytes(payload, "big") << 16
        elif rectype in (0x03, 0x05):  # Start segment/linear address — ignore for flashing
            continue
        else:
            continue  # Unknown record types are skipped
    return mem


def read_response(ser: serial.Serial, timeout: float = 2.0) -> tuple[int, bytes]:
    """Read one SOF-framed response from the serial port or raise TimeoutError."""
    deadline = time.time() + timeout  # Absolute wall-clock deadline
    buf = bytearray()  # Accumulator for streaming bytes
    while time.time() < deadline:
        if ser.in_waiting:  # Bytes available from the OS driver
            buf.extend(ser.read(ser.in_waiting))  # Append everything currently waiting
        # Resync: drop leading bytes until buffer starts with SOF0 SOF1 (or shrinks)
        while len(buf) >= 2 and (buf[0] != SOF0 or buf[1] != SOF1):
            del buf[0]
        if len(buf) >= 5 and buf[0] == SOF0 and buf[1] == SOF1:
            ln = buf[3] | (buf[4] << 8)  # Declared payload length (little-endian)
            if ln > 512:  # Sanity reject absurd lengths to avoid hanging
                del buf[0]
                continue
            need = 5 + ln + 2  # SOF(2)+cmd(1)+len(2)+payload(ln)+crc(2)
            if len(buf) < need:  # Frame not complete yet
                time.sleep(0.005)
                continue
            pkt = bytes(buf[:need])  # Slice out one complete frame
            del buf[:need]  # Remove it from the stream buffer
            body = pkt[2:-2]  # Bytes covered by CRC (cmd..payload)
            crc_rx = pkt[-2] | (pkt[-1] << 8)  # Trailer CRC from wire
            if crc16_ccitt(body) != crc_rx:
                raise RuntimeError("response CRC mismatch")
            resp_cmd = body[0]
            resp_len = body[1] | (body[2] << 8)
            resp_pl = body[3 : 3 + resp_len]
            return resp_cmd, resp_pl  # Parsed opcode and payload
        else:
            time.sleep(0.005)  # Brief pause before polling again
    raise TimeoutError("timeout waiting for bootloader response")


def expect_ack(ser: serial.Serial, echo: int) -> None:
    """Require an ACK that echoes the given command; raise on NACK or mismatch."""
    cmd, pl = read_response(ser)
    if cmd == CMD_NACK:
        reason = pl[1] if len(pl) > 1 else 0xFF  # Reason byte if present
        raise RuntimeError(f"NACK (cmd={pl[0]:02x} reason={reason:02x})")
    if cmd != CMD_ACK or pl != bytes([echo]):  # Must be ACK with matching echo
        raise RuntimeError(f"unexpected response cmd={cmd:02x} pl={pl!r}")


def main() -> int:
    """CLI entry: parse HEX, talk to bootloader, erase/write pages, then GO_APP."""
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True)  # Serial device, e.g. COM3 or /dev/ttyUSB0
    ap.add_argument("--hex", dest="hexfile", required=True)  # Application Intel HEX path
    ap.add_argument("--baud", type=int, default=115200)  # Must match device UART_BAUD
    args = ap.parse_args()

    with open(args.hexfile, "r", encoding="ascii", errors="ignore") as f:
        mem = parse_ihex(f.read())  # Load sparse byte map from the HEX file

    if not mem:
        print("No records parsed from HEX", file=sys.stderr)
        return 2

    max_addr = max(mem)
    if max_addr > APP_END:  # Refuse images that would overwrite the bootloader region
        print(f"HEX extends past application region (>{APP_END:#x})", file=sys.stderr)
        return 2

    ser = serial.Serial(args.port, args.baud, timeout=0.1)  # Open port with short read timeout
    time.sleep(0.2)  # Allow USB-serial adapters to settle after open
    ser.reset_input_buffer()   # Drop noise from reset / DTR toggles
    ser.reset_output_buffer()

    ser.write(frame_packet(CMD_INFO, b""))  # Probe: ask bootloader for INFO
    cmd, pl = read_response(ser, timeout=1.0)
    if cmd != CMD_INFO or len(pl) != 6:  # Expect INFO reply with 6-byte map payload
        print(
            "No valid INFO reply — is the bootloader running (BOOTRST fuses, reset)?",
            file=sys.stderr,
        )
        print(f"Got cmd={cmd:02x} payload_len={len(pl)}", file=sys.stderr)
        return 3

    pages = set()
    for a in mem:  # Collect unique page-base addresses covered by the HEX
        if a > APP_END:
            continue
        pages.add(a & ~(FLASH_PAGE - 1))  # Align down to 128-byte page boundary

    page_list = sorted(pages, reverse=True)  # Program high pages first
    if 0 in page_list:  # Leave page 0 (reset vectors) for last so a failed update is safer
        page_list.remove(0)
        page_list.append(0)

    for addr in page_list:
        chunk = bytearray(FLASH_PAGE)  # Full page buffer; unpadded bytes stay 0xFF (erased)
        for i in range(FLASH_PAGE):
            chunk[i] = mem.get(addr + i, 0xFF)  # Fill from sparse map or leave erased

        ser.write(frame_packet(CMD_ERASE_PAGE, struct.pack("<H", addr)))  # Erase page
        expect_ack(ser, CMD_ERASE_PAGE)

        # Write page: little-endian address followed by 128 data bytes
        ser.write(frame_packet(CMD_WRITE_PAGE, struct.pack("<H", addr) + bytes(chunk)))
        expect_ack(ser, CMD_WRITE_PAGE)

    ser.write(frame_packet(CMD_GO_APP, b""))  # Ask device to leave bootloader
    expect_ack(ser, CMD_GO_APP)
    print("Update complete; device should run application.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())  # Run CLI and propagate its exit code
