#!/usr/bin/env python3
"""Set an AirPuck up over the USB cable: Wi-Fi, MQTT broker and (optionally) a TLS pre-shared key.

Nothing is sent over the radio, so there is no setup traffic for anyone to record. Put the device in
setup mode first (hold the USER button for 3 s until the display shows WI-FI SETUP), then run:

    tools/provision.py --port /dev/cu.usbmodem1101 --ssid "Home Net" --mqtt mqtts://user:pass@broker:8883
    tools/provision.py --port /dev/cu.usbmodem1101 --psk-identity airpuck-1 --psk-key <64 hex digits>
    tools/provision.py --port /dev/cu.usbmodem1101 --status

The Wi-Fi password is asked for without echo unless --password-stdin is given. Secrets are never
printed. Uses only the Python standard library (macOS and Linux).
"""
from __future__ import annotations

import argparse
import getpass
import os
import select
import sys
import termios
import time

REPLY_TIMEOUT_S = 5.0


def open_port(path: str) -> int:
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    attrs = termios.tcgetattr(fd)
    attrs[0] = 0                                        # iflag: raw input
    attrs[1] = 0                                        # oflag: raw output
    attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    attrs[3] = 0                                        # lflag: no echo, no canonical mode
    attrs[4] = attrs[5] = termios.B115200               # ignored by USB Serial/JTAG, harmless
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    termios.tcflush(fd, termios.TCIOFLUSH)
    return fd


def read_reply(fd: int) -> str:
    """Returns the next line that starts with OK or ERR; the device's log lines are skipped."""
    buffer = b""
    deadline = time.monotonic() + REPLY_TIMEOUT_S
    while time.monotonic() < deadline:
        ready, _, _ = select.select([fd], [], [], 0.1)
        if ready:
            buffer += os.read(fd, 256)
        while b"\n" in buffer:
            line, buffer = buffer.split(b"\n", 1)
            text = line.decode(errors="replace").strip()
            if text == "OK" or text.startswith("ERR") or text.startswith("STATUS"):
                return text
    raise SystemExit("no answer from the device: is it in setup mode (hold USER for 3 s)?")


def send(fd: int, *words: str) -> str:
    os.write(fd, (" ".join(words) + "\n").encode())
    return read_reply(fd)


def hexed(text: str) -> str:
    return text.encode("utf-8").hex()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--port", required=True, help="serial device, e.g. /dev/cu.usbmodem1101")
    parser.add_argument("--ssid", help="Wi-Fi network name")
    parser.add_argument("--open-network", action="store_true", help="the network has no password")
    parser.add_argument("--password-stdin", action="store_true", help="read the Wi-Fi password from stdin")
    parser.add_argument("--mqtt", help="broker URI (mqtts://user:pass@host:8883); 'none' clears it")
    parser.add_argument("--psk-identity", help="TLS pre-shared key identity")
    parser.add_argument("--psk-key", help="TLS pre-shared key as hex (32 bytes = 64 hex digits recommended)")
    parser.add_argument("--clear-psk", action="store_true", help="remove the pre-shared key")
    parser.add_argument("--status", action="store_true", help="show what is configured")
    args = parser.parse_args()
    if bool(args.psk_identity) != bool(args.psk_key):
        parser.error("--psk-identity and --psk-key go together")

    fd = open_port(args.port)
    try:
        steps: list[tuple[str, tuple[str, ...]]] = []
        if args.ssid:
            password = ""
            if not args.open_network:
                password = sys.stdin.readline().rstrip("\n") if args.password_stdin else getpass.getpass("Wi-Fi password: ")
            steps.append(("Wi-Fi", ("WIFI", hexed(args.ssid)) + ((hexed(password),) if password else ())))
        if args.mqtt:
            steps.append(("MQTT broker", ("MQTT",) if args.mqtt == "none" else ("MQTT", hexed(args.mqtt))))
        if args.psk_identity:
            try:
                bytes.fromhex(args.psk_key)
            except ValueError:
                parser.error("--psk-key must be hex")
            steps.append(("pre-shared key", ("PSK", hexed(args.psk_identity), args.psk_key.lower())))
        if args.clear_psk:
            steps.append(("pre-shared key removal", ("PSK",)))
        for label, words in steps:
            reply = send(fd, *words)
            print(f"{label}: {reply}")
            if reply != "OK":
                return 1
        if args.status or not steps:
            print(send(fd, "STATUS"))
        if steps:
            print("restarting:", send(fd, "DONE"))
        return 0
    finally:
        os.close(fd)


if __name__ == "__main__":
    sys.exit(main())
