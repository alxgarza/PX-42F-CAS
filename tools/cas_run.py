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


def read_until(fd, done, timeout):
    """What the console writes until done(text) or the timeout: text, ok."""
    out, end = b"", time.time() + timeout
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            try:
                out += os.read(fd, 4096)
            except BlockingIOError:
                pass
            text = out.decode(errors="replace").replace("\r\n", "\n")
            if done(text):
                return text, True
    return out.decode(errors="replace").replace("\r\n", "\n"), False


def start(fd):
    """The banner a terminal opening the port gets, then costs on (console.c's
    !COST ON): each answer ends with its cost line, then the prompt."""
    read_until(fd, lambda t: False, 0.5)
    os.write(fd, b"!COST ON\r")
    read_until(fd, lambda t: "Costs shown." in t and t.endswith("\n> "), 5)


def ask(fd, expr, timeout):
    """expr evaluated: "> expr", the answer, its cost line. Not ok when a
    screen open on the calculator (a list, the settings) answers Busy."""
    os.write(fd, (expr + "\r").encode())
    text, ok = read_until(fd, lambda t: ("most" in t and t.endswith("]\n> ")) or
                          ("Busy:" in t and t.endswith("\n> ")), timeout)
    ok = ok and "Busy:" not in text
    lines = text.split("\n")
    return "\n".join(["> " + expr] + lines[1:-1]), ok


def main():
    args, timeout = sys.argv[1:], 120.0
    if "--timeout" in args:
        i = args.index("--timeout")
        timeout = float(args[i + 1])
        del args[i:i + 2]
    if args[:1] == ["-f"]:
        args = [l.strip() for l in open(args[1]) if l.strip() and not l.startswith("#")]
    fd = open_port()
    start(fd)
    for expr in args:
        text, ok = ask(fd, expr, timeout)
        print(text if ok or "Busy:" in text else text + f"\n!! no answer in {timeout:.0f} s")
        if not ok:
            break
    os.close(fd)


if __name__ == "__main__":
    main()
