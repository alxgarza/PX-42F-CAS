#!/usr/bin/env python3
"""Screenshots of the CAS on the calculator, by a script of steps (the
manual's and the website's pictures). The CAS must be running and on USB.

    tools/cas_shots.py SCRIPT OUTDIR

A script is lines of:
    EVAL expr             evaluated on the console (it goes on the stack)
    KEYS k1 k2 ...        keys pressed by name (the CAS's !KEYS: F1-F6 STO
                          RCL RDN SIN COS TAN ENTER SWAP CHS E BSP UP DOWN
                          SHIFT EXIT RS 0-9 DOT ADD SUB MUL DIV), and
                          SHOT:name, the screen at that point as name.png
    # a comment
Each picture is the 250 x 122 screen, 1-bit; --site also writes it as the
website's screens are (3x, the LCD's colours, a 20 px margin: ImageMagick)."""
import base64, os, subprocess, sys, time, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cas_run import open_port, read_until  # noqa: E402

LCD_BG, LCD_INK = "#d6dac8", "#1b1c1a"


def shots_in(text):
    """The PNGs between SCREENSHOT BEGIN and END, in order."""
    out = []
    while "SCREENSHOT BEGIN" in text and "SCREENSHOT END" in text:
        body = text.split("SCREENSHOT BEGIN", 1)[1].split("SCREENSHOT END", 1)[0]
        png = base64.b64decode("".join(body.split()), validate=True)
        assert png[:8] == b"\x89PNG\r\n\x1a\n"
        idat = png.index(b"IDAT")
        zlib.decompress(png[idat + 4:-16])  # its own checksum: bytes lost on the way
        out.append(png)
        text = text.split("SCREENSHOT END", 1)[1]
    return out


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    site = "--site" in sys.argv
    if len(args) != 2:
        sys.exit(__doc__)
    script, outdir = args
    os.makedirs(outdir, exist_ok=True)
    fd = open_port()
    read_until(fd, lambda t: False, 0.5)
    for raw in open(script):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        verb, _, rest = line.partition(" ")
        if verb == "EVAL":
            os.write(fd, (rest + "\r").encode())
            read_until(fd, lambda t: t.endswith("> "), 60)
        elif verb == "KEYS":
            names, tokens = [], []
            for k in rest.split():
                if k.startswith("SHOT:"):
                    names.append(k[5:])
                    tokens.append("SHOT")
                else:
                    tokens.append(k)
            os.write(fd, ("!KEYS " + " ".join(tokens) + "\r").encode())
            text, ok = read_until(fd, lambda t: t.count("SCREENSHOT END") >= len(names), 60 + 5 * len(names))
            pngs = shots_in(text)
            short = len(pngs) != len(names)
            for name, png in zip(names, pngs):
                path = os.path.join(outdir, name + ".png")
                with open(path, "wb") as f:
                    f.write(png)
                if site:
                    subprocess.run(["magick", path, "+level-colors", f"{LCD_INK},{LCD_BG}", "-filter", "point",
                                    "-resize", "300%", "-bordercolor", LCD_BG, "-border", "20", "-dither", "None",
                                    "-colors", "2", "PNG8:" + os.path.join(outdir, name + "-site.png")], check=True)
                print(path)
            if short:
                sys.exit(f"{len(pngs)} of {len(names)} screenshots came back for: {line}")
            time.sleep(0.3)
        else:
            sys.exit(f"Not a step: {line}")
    os.close(fd)


if __name__ == "__main__":
    main()
