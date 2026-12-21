"""Make the Grim Reaper's counter labels SORA and ROXAS (TODO 1.291, 3.31; src/dll/mission_sync.cpp's kPlayerCounters).

Usage: py tools/make_counter_label.py [out folder] [--sheet preview.png]
       (default out: build/mod_assets/labels, as the title labels; tools/deploy.py runs it)

The fight's counter 0 (the host's Sora's medals) draws its label, sprite 0 of its sequence, from texels 1,46 - 96,63
of its picture; the PC draws the HD copy remastered/msn/<lang>/CA01_MS204.bar/<LANG>_CA01_MS204_bar0.png (L2112).
The game's own label there reads SORA and stays. This tool writes ROXAS LABEL_SHIFT texel rows lower, where nothing
draws; our DLL gives the friend's counter (Roxas, DECISIONS) a copy of the sequence with sprite 0 moved down as many
rows. ROXAS is SORA's own letters laid out again; the font has no X in any mission picture (L2433), so the X is two
strokes drawn as thick and as steep as K's arms in BERSERK (Olympus's mission picture, the same font). Every letter is
drawn from its yellow alone, with the labels' black shadow put back under it; SORA drawn that way must match the
game's picture, or the tool exits.

Source of each file: what the game would show without our mod (make_title_label.py's rule). Nothing from the game
is kept in the repo: the PNGs are made on this PC (build/ is ignored by git).
"""
import pathlib
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from make_title_label import ALPHA_MIN, BASE, ROOT, mod_order, source_for  # noqa: E402

MISSION = "CA01_MS204.bar"
LABEL = (1, 46, 96, 63)  # texels: the label sprite (sprite 0 of ct_c_0.sqd, L2112)
LABEL_SHIFT = 19         # texel rows: kPlayerCounters' row in mission_sync.cpp moves the friend's label as much
FREE = (0, 64, 104, 85)  # texels no sprite of the sequence uses (L2112)
SHADOW, SHADOW_ALPHA = 2, 127  # the labels' black shadow: texels right and down, its alpha (L2433)
YELLOW = (255, 253, 0)         # the letters' face
X_SLOPE, X_THICK = 11 / 13, 2.5  # K's arms in BERSERK: columns a row, and texels across a row
SELF_CHECK = 6.0  # SORA redrawn: mean alpha error allowed, of 255 (each language's picture: about 1.8)


def scaled(box, s):
    return tuple(round(v * s) for v in box)


def ink(a):
    return a[..., 3] > ALPHA_MIN


def cover(a):
    """The yellow face's coverage, 0 to 1: yellow over nothing (its alpha) or over the black shadow (its green)."""
    a = a.astype(float)
    yellow = (a[..., 2] < 90) & (a[..., 0] > 0.8 * a[..., 1]) & (a[..., 1] > 40)
    return np.where(yellow, a[..., 3] / 255 * np.minimum(1, a[..., 1] / YELLOW[1]), 0)


def spans(f):
    """The column spans of the letters' faces, left to right."""
    cols = list((f > 0.5).any(axis=0)) + [False]
    out, start = [], None
    for x, c in enumerate(cols):
        if c and start is None:
            start = x
        elif not c and start is not None:
            out.append((start, x))
            start = None
    return out


def x_glyph(h, s, ss=4):
    """An X h rows tall: two strokes X_THICK texels across, X_SLOPE columns a row, as K's arms (L2433)."""
    thick = X_THICK * s
    w = int(np.ceil((h - 1) * X_SLOPE + thick))
    y, x = np.mgrid[0:h * ss, 0:w * ss] / ss
    up = (x >= (h - 1 - y) * X_SLOPE) & (x < (h - 1 - y) * X_SLOPE + thick)
    down = (x >= y * X_SLOPE) & (x < y * X_SLOPE + thick)
    return (up | down).astype(float).reshape(h, ss, w, ss).mean(axis=(1, 3))


def render(shape, placed, s):
    """The label: each (coverage, x, y) in yellow over the black shadow, as an RGBA picture of `shape`."""
    f = np.zeros(shape)
    for g, x, y in placed:
        h, w = g.shape
        f[y:y + h, x:x + w] = np.maximum(f[y:y + h, x:x + w], g)
    d = round(SHADOW * s)
    sh = np.zeros(shape)
    sh[d:, d:] = f[:-d, :-d] * SHADOW_ALPHA / 255
    a = f + sh * (1 - f)
    rgb = (np.array(YELLOW) * f[..., None] + np.array([0, 0, 0]) * (sh * (1 - f))[..., None]) / np.maximum(a, 1e-6)[..., None]
    out = np.zeros(shape + (4,))
    out[..., :3] = rgb
    out[..., 3] = a * 255
    return out.round().clip(0, 255).astype(np.uint8)


def relabel(pic):
    """The picture with ROXAS LABEL_SHIFT rows under the game's SORA. Exits on a picture it doesn't know."""
    s = pic.width / 128
    box = scaled(LABEL, s)
    a = np.asarray(pic)
    fx0, fy0, fx1, fy1 = scaled(FREE, s)
    if ink(a[fy0:fy1, fx0:fx1]).any():
        sys.exit("the rows under the label aren't empty: not the picture this tool knows")
    lab = np.asarray(pic.crop(box))
    f = cover(lab)
    sp = spans(f)
    if len(sp) != 4:
        sys.exit(f"the label has {len(sp)} letters, not SORA's 4: not the picture this tool knows")
    rows = np.where((f > 0.5).any(axis=1))[0]
    top, height = rows[0], rows[-1] + 1 - rows[0]
    s_, o_, r_, a_ = (f[:, x0 - 1:x1 + 1] for x0, x1 in sp)  # one column more each side: the letters' soft edge
    xs = [x0 - 1 for x0, _ in sp]
    error = np.abs(render(f.shape, [(g, x, 0) for g, x in zip((s_, o_, r_, a_), xs)], s)[..., 3].astype(float)
                   - lab[..., 3]).mean()
    print(f"  SORA redrawn: mean alpha error {error:.2f} of 255")
    if error > SELF_CHECK:
        sys.exit("SORA redrawn from its yellow doesn't match the picture: not the label this tool knows")
    gap = round(np.mean([sp[i + 1][0] - sp[i][1] for i in range(3)]))  # faces apart, as in SORA
    x, placed = sp[0][0], []
    for g, y in ((r_, 0), (o_, 0), (x_glyph(height, s), top), (a_, 0), (s_, 0)):
        soft = 0 if y else 1  # SORA's letters carry one soft column each side
        placed.append((g, x - soft, y))
        x += g.shape[1] - 2 * soft + gap
    if x - gap + round(SHADOW * s) > lab.shape[1]:
        sys.exit("ROXAS doesn't fit the label sprite")
    out = pic.copy()
    out.paste(Image.fromarray(render(f.shape, placed, s)), (box[0], box[1] + round(LABEL_SHIFT * s)))
    return out


def main():
    args = sys.argv[1:]
    sheet = None
    if "--sheet" in args:
        i = args.index("--sheet")
        sheet = pathlib.Path(args[i + 1])
        del args[i:i + 2]
    out_dir = pathlib.Path(args[0]) if args else ROOT / "build" / "mod_assets" / "labels"
    mods = mod_order()
    made = []
    for lang_dir in sorted(p for p in (BASE / "msn").iterdir() if (p / MISSION).is_file()):
        lang = lang_dir.name
        rel = f"remastered/msn/{lang}/{MISSION}/{lang.upper()}_{MISSION.replace('.bar', '')}_bar0.png"
        src = source_for(rel, mods)
        if not src:
            print(f"{lang}: no {rel}, skipped")
            continue
        print(f"{lang}: {src}")
        pic = relabel(Image.open(src).convert("RGBA"))
        dest = out_dir / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        pic.save(dest)
        made.append(pic)
        print(f"{lang}: {dest}")
    if not made:
        sys.exit("no counter picture found")
    if sheet:
        w = made[0].width
        img = Image.new("RGBA", (w * len(made), made[0].height), (60, 60, 90, 255))
        for k, pic in enumerate(made):
            img.alpha_composite(pic, (k * w, 0))
        img.save(sheet)


if __name__ == "__main__":
    main()
