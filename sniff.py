"""Listen-only serial sniffer for the robot's RJ12 port.

    python sniff.py                 list the serial ports
    python sniff.py COM5            sweep common baud rates, 6 s each
    python sniff.py COM5 115200 20  one baud rate, for 20 seconds

Transmits nothing. Ever. Wire only the robot's TX (RJ12 pin 6) and GND
(pin 2) for this; leave the robot's RX unconnected. Nothing this script
does can change the robot's state.

What it is looking for: the robot sends unsolicited PING chunks, which
are the single byte 0x01. At the wrong baud rate you get a wash of high
bytes and framing errors; at the right one you get clean, sparse 0x01s.
"""
import sys
import time
from collections import Counter

import serial
import serial.tools.list_ports

BAUDS = [115200, 57600, 38400, 19200, 9600, 4800]


def list_ports():
    ports = list(serial.tools.list_ports.comports())
    if not ports:
        print("no serial ports found - is the FTDI adapter plugged in?")
        return
    print("serial ports:")
    for p in ports:
        print("  %-8s %s" % (p.device, p.description))
        if p.hwid:
            print("           %s" % p.hwid)


def listen(port, baud, secs):
    try:
        s = serial.Serial(port, baud, timeout=0.2,
                          bytesize=8, parity="N", stopbits=1,
                          rtscts=False, dsrdtr=False)
    except Exception as e:                      # noqa: BLE001
        print("  %6d  cannot open: %s" % (baud, e))
        return

    # Assert RTS and DTR: plenty of RS-232 devices stay mute until they
    # see them. This drives the adapter's own lines, not the robot's.
    try:
        s.rts = True
        s.dtr = True
    except Exception:                           # noqa: BLE001
        pass

    s.reset_input_buffer()
    data = bytearray()
    end = time.time() + secs
    while time.time() < end:
        chunk = s.read(256)
        if chunk:
            data += chunk
    s.close()

    if not data:
        print("  %6d  silence" % baud)
        return

    c = Counter(data)
    printable = sum(v for k, v in c.items() if 32 <= k < 127)
    highbits = sum(v for k, v in c.items() if k >= 128)
    pings = c.get(1, 0)
    print("  %6d  %5d bytes | 0x01 x%-4d | high %3d%% | printable %3d%% | top %s"
          % (baud, len(data), pings,
             100 * highbits // len(data), 100 * printable // len(data),
             ", ".join("%02X:%d" % (k, v) for k, v in c.most_common(4))))
    print("           first 48: %s" % data[:48].hex(" "))


def main():
    if len(sys.argv) < 2:
        list_ports()
        print("\nthen: python sniff.py COM<n>")
        return 0

    port = sys.argv[1]
    if len(sys.argv) >= 3:
        listen(port, int(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 10)
        return 0

    print("listening on %s, transmitting nothing" % port)
    for b in BAUDS:
        listen(port, b, 6)
    print("\nA baud rate showing sparse 0x01 and little else is the robot's PING.")
    print("Silence everywhere may mean the robot only talks when spoken to,")
    print("or that RTS is needed, or that this port is not the protocol UART.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
