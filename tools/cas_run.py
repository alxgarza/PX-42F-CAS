#!/usr/bin/env python3
"""Sends expressions to the CAS program's USB console (cas_main.c: a
line typed there is evaluated as if on the keys) and prints each answer
with its cost line ("[... ms; heap ...]"). Start the CAS first: !CAS on the
PX firmware's console (tools/console.py '!CAS'), or its icon.

    tools/cas_run.py 'factor(x^20-1)' '100!'
    tools/cas_run.py -f exprs.txt        (one a line; # comments)
    --timeout S                          (each; default 120)"""
import glob, os, select, sys, termios, time, tty


def open_port():
    ports = sorted(glob.glob("/dev/cu.usbmodem*"))
    if not ports:
        sys.exit("no /dev/cu.usbmodem* port: is the CAS running?")
    fd = os.open(ports[0], os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    tty.setraw(fd)
    attrs = termios.tcgetattr(fd)
    attrs[2] |= termios.CLOCAL | termios.CREAD
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    return fd


def ask(fd, expr, timeout):
    os.write(fd, (expr + "\r").encode())
    out, end = b"", time.time() + timeout
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            try:
                out += os.read(fd, 4096)
            except BlockingIOError:
                pass
            if b"most" in out and out.rstrip().endswith(b"]"):
                return out.decode(errors="replace").strip(), True
    return out.decode(errors="replace").strip(), False


def main():
    args, timeout = sys.argv[1:], 120.0
    if "--timeout" in args:
        i = args.index("--timeout")
        timeout = float(args[i + 1])
        del args[i:i + 2]
    if args[:1] == ["-f"]:
        args = [l.strip() for l in open(args[1]) if l.strip() and not l.startswith("#")]
    fd = open_port()
    for expr in args:
        text, ok = ask(fd, expr, timeout)
        print(text if ok else text + f"\n!! no answer in {timeout:.0f} s")
        if not ok:
            break
    os.close(fd)


if __name__ == "__main__":
    main()
