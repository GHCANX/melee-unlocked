"""Friends room select (mu_friends4_css.inc): is the help line centred on the grey strip under the doors, and is door
1's name centred in its plate, in a hidden capture of any window size? Owner 12-06: both must sit in the middle at every
window size and aspect, not only at 1440 x 1080.

    python tools/f4_centring_check.py <capture.png|ppm> [...] [--tolerance 2]

For each picture: the game picture (the part that is not the black bars), the strip (its light top edge, found going up
from the picture's foot at the picture's left; its inside from under that edge to the picture's foot), the help line's
ink (its white letters on the strip), door 1's plate (the biggest black field in the door's lower part: its inside) and
the name's ink in it. Prints each offset in pixels; exit 1 when one is over the tolerance.
"""
import argparse
import sys

import numpy as np
from PIL import Image
from scipy import ndimage


def picture_box(a):
    lit = a.max(axis=2) > 12
    cols, rows = np.where(lit.any(axis=0))[0], np.where(lit.any(axis=1))[0]
    return cols[0], rows[0], cols[-1] + 1, rows[-1] + 1


def measure(path):
    a = np.asarray(Image.open(path).convert("RGB")).astype(int)
    x0, y0, x1, y1 = picture_box(a)
    w, h = x1 - x0, y1 - y0
    out = {"size": f"{a.shape[1]}x{a.shape[0]}", "picture": (x0, y0, x1, y1)}
    # The strip: at the picture's left (no letters there), up from the foot while the strip's grey lasts, then its
    # light edge (brighter than the strip by 25 or more).
    cx = x0 + int(w * 0.02)
    lum = a[:, cx, :].mean(axis=1)
    base = np.median(lum[y1 - max(8, h // 40):y1])
    y = y1 - 1 - max(2, h // 200)   # the picture's last rows are a little darker (its edge)
    while y > y0 + h // 2 and abs(lum[y] - base) < 18:
        y -= 1
    edge_bottom = y
    while y > y0 + h // 2 and lum[y] - base >= 18:
        y -= 1
    if not lum[edge_bottom] - base >= 18:
        out["error"] = "no strip edge"
        return out
    inside0, inside1 = edge_bottom + 1, y1
    out["strip"] = (y + 1, inside0, inside1)
    # The help line's ink: white letters in the strip.
    band = a[inside0:inside1, x0:x1]
    ink = band.min(axis=2) > 185
    ys, xs = np.where(ink)
    if len(ys) == 0:
        out["error"] = "no help line on the strip"
        return out
    gy0, gy1 = inside0 + ys.min(), inside0 + ys.max() + 1
    gx0, gx1 = x0 + xs.min(), x0 + xs.max() + 1
    out["hint_ink"] = (gx0, gy0, gx1, gy1)
    out["hint_dy"] = ((gy0 + gy1) - (inside0 + inside1)) / 2.0
    out["hint_dx"] = ((gx0 + gx1) - (x0 + x1)) / 2.0   # the strip spans the picture: its middle is the picture's
    out["hint_gap"] = (gy0 - inside0, inside1 - gy1)
    # Door 1's plate: the biggest black field in the door's lower part (fractions of the picture, measured on the
    # 1440 x 1080 capture: x 0.06 to 0.30, y 0.76 to 0.92), its inside; the name's ink inside it.
    # True widescreen draws the select in the middle at 1314 / 1080 of its height: the doors' fractions are of that.
    cw = min(w, int(round(h * 1314 / 1080)))
    c0 = x0 + (w - cw) // 2
    sx0, sx1, sy0, sy1 = c0 + int(cw * 0.06), c0 + int(cw * 0.30), y0 + int(h * 0.76), y0 + int(h * 0.92)
    reg = a[sy0:sy1, sx0:sx1]
    black = reg.max(axis=2) < 40
    lab, n = ndimage.label(black)
    if n == 0:
        out["error"] = "no plate"
        return out
    # The plate: the black field holding the most letters (its holes); the P1 panel under it is black too but empty.
    best, filled = -1, None
    sizes = ndimage.sum(black, lab, range(1, n + 1))
    for k in np.argsort(sizes)[::-1][:6]:
        comp = lab == k + 1
        f = ndimage.binary_fill_holes(comp)
        holes = int(f.sum() - comp.sum())
        if holes > best:
            best, filled = holes, f
    ys, xs = np.where(filled)
    px0, py0, px1, py1 = sx0 + xs.min(), sy0 + ys.min(), sx0 + xs.max() + 1, sy0 + ys.max() + 1
    out["plate"] = (px0, py0, px1, py1)
    inner = a[py0:py1, px0:px1]
    name = inner.min(axis=2) > 150
    ys, xs = np.where(name)
    if len(ys) == 0:
        out["error"] = "no name in the plate"
        return out
    nx0, ny0, nx1, ny1 = px0 + xs.min(), py0 + ys.min(), px0 + xs.max() + 1, py0 + ys.max() + 1
    out["name_ink"] = (nx0, ny0, nx1, ny1)
    out["name_dx"] = ((nx0 + nx1) - (px0 + px1)) / 2.0
    out["name_dy"] = ((ny0 + ny1) - (py0 + py1)) / 2.0
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pictures", nargs="+")
    ap.add_argument("--tolerance", type=float, default=2.0)
    args = ap.parse_args()
    bad = 0
    for p in args.pictures:
        m = measure(p)
        if "error" in m:
            print(f"{p}: {m['size']} {m['error']}")
            bad += 1
            continue
        worst = max(abs(m["hint_dy"]), abs(m["hint_dx"]), abs(m["name_dx"]), abs(m["name_dy"]))
        ok = worst <= args.tolerance
        bad += not ok
        print(f"{'ok  ' if ok else 'OFF '} {p}: {m['size']} picture {m['picture']} strip inside {m['strip'][1]}..{m['strip'][2]} "
              f"hint ink {m['hint_ink']} dy {m['hint_dy']:+.1f} dx {m['hint_dx']:+.1f} (gaps {m['hint_gap']}); "
              f"plate {m['plate']} name ink {m['name_ink']} dx {m['name_dx']:+.1f} dy {m['name_dy']:+.1f}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
