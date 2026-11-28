#!/usr/bin/env python3
"""Sends every example in catalog.c to the CAS (running, its console on
USB: tools/cas_run.py) and reports those this Giac doesn't know: an error,
or the example given back unevaluated. Also checks each example fits a
list's row (29 characters).

    tools/catalog_check.py"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))
from cas_run import ask, open_port, start  # noqa: E402

ROW_CHARS = 29


def examples():
    src = open(os.path.join(os.path.dirname(__file__), "..", "catalog.c")).read()
    return re.findall(r'\{"([^"]+\()([^"]*)", "([^"]*)"\}', src)


def main():
    fd = open_port()
    start(fd)
    bad = 0
    for head, rest, what in examples():
        ex = head + rest
        if len(ex) > ROW_CHARS:
            print(f"TOO LONG {ex} ({len(ex)} > {ROW_CHARS})")
            bad += 1
        text, ok = ask(fd, ex, 60)
        lines = text.splitlines()
        answer = lines[-2] if ok and len(lines) >= 3 else ""
        unknown = (not ok or "rror" in answer or "undef" in answer
                   or answer.replace(" ", "") == ex.replace(" ", ""))
        print(f"{'BAD ' if unknown else 'ok  '} {ex:30} -> {answer if ok else '(no answer)'}")
        bad += unknown
    os.close(fd)
    print(f"{bad} to look at" if bad else "all known")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
