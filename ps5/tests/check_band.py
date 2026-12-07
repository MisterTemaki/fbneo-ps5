#!/usr/bin/env python3
"""check_band.py file.ppm boot.log side  -- 2.5 (TATE mode): the tate-test program draws a red picture with a blue band
along one edge. The last "[video] picture ... -> x,y wxh" line of boot.log is where the picture is; the middle of its
`side` (top, bottom, left or right), a few pixels in, must be blue, and the middle of the three other sides red. The
colours are told by their strongest channel, so the picture darkened under a menu counts too. Scaled to the dump's
size (a 720p scan-out)."""
import re
import sys

dump, log, side = sys.argv[1:4]
rect = None
for line in open(log, errors="replace"):
    m = re.search(r"\[video\] picture .* -> (\d+),(\d+) (\d+)x(\d+)", line)
    if m:
        rect = tuple(map(int, m.groups()))
if not rect:
    print("no picture line in", log)
    sys.exit(1)
with open(dump, "rb") as f:
    data = f.read()
parts = data.split(b"\n", 3)
w, h = map(int, parts[1].split())
px = parts[3]
sx, sy = w / 1920, h / 1080
x, y, rw, rh = rect
inset = 12


def colour(cx, cy):
    o = (int(cy * sy) * w + int(cx * sx)) * 3
    r, g, b = px[o], px[o + 1], px[o + 2]
    if max(r, g, b) < 12:
        return "black", (r, g, b)
    top = max(r, g, b)
    others = sorted((r, g, b))[1]
    if top < 1.5 * max(others, 1):
        return "other", (r, g, b)
    return ("red", "green", "blue")[(r, g, b).index(top)], (r, g, b)


points = {
    "top": (x + rw // 2, y + inset),
    "bottom": (x + rw // 2, y + rh - 1 - inset),
    "left": (x + inset, y + rh // 2),
    "right": (x + rw - 1 - inset, y + rh // 2),
}
ok = True
for name, (cx, cy) in points.items():
    want = "blue" if name == side else "red"
    got, rgb = colour(cx, cy)
    good = got == want
    ok &= good
    print(f"{name} ({cx},{cy}) = {rgb} ({got}) expected {want}: {'ok' if good else 'FAIL'}")
print("rect", rect, "ok" if ok else "FAIL")
sys.exit(0 if ok else 1)
