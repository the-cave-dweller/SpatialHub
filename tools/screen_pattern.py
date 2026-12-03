"""screen_pattern.py - the pictures of `spatialhub screentest` (assets/screentest): text and bars at five depths, in fifteen places of the screen.

  python3 tools/screen_pattern.py OUT.png [letters | phase-left | phase-right | zones-left | zones-right | black-left | black-right | hdr]

With `letters`, another one: nine places with an L that only the left eye has to see and an R that only the right one has to.
`phase-left` and `phase-right`: thirteen numbered columns, black for that eye and white for the other one. `zones-left` and
`zones-right`: the same thirteen, small, in each of nine zones (A to C across, 1 to 3 down). `black-left` and `black-right`: all black
for that eye; for the other one, five columns of red, green, blue and white, the second and the fourth of them black too: what those two
look like is the black of the panel and of the eyes, and what the others have besides is what leaks. `hdr`: two rows, blue for one eye and black for
the other, and two sides: whether the eyes mix in HDR and whether converting the colours before the weave cures it (src/hdr_eyes.h).

Side by side, 3840x2160. Columns A to E are at +6, +3, 0, -4 and -9 points of the panel for each eye (+ comes out of the screen), the
depths of the test that found the lens field's error on Windows; rows 1 to 3 are the top, the middle and the bottom. A double edge in one
row only is an error of the field; in column E only, what the panel itself lets through."""
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

W, H, SHIFTS = 3840, 2160, (6, 3, 0, -4, -9)


def font(size):
    for f in ("/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(f, size)
        except OSError:
            continue
    return ImageFont.load_default(size)


def eye(sign):
    im = Image.new("RGB", (W, H), (58, 62, 70))
    d = ImageDraw.Draw(im)
    big, small = font(150), font(44)
    for row in range(3):
        for col, s in enumerate(SHIFTS):
            x = col * W // 5 + 70 + sign * s      # the left eye sees what comes out further to the right
            y = row * H // 3 + 60
            d.text((x, y), "ABCDE"[col] + "123"[row], font=big, fill=(255, 255, 255))
            d.text((x + 300, y + 30), "lee esto", font=small, fill=(255, 255, 255))
            d.text((x + 300, y + 90), "read this", font=small, fill=(20, 20, 20))
            for k, w in enumerate((3, 6, 12, 24)):      # bars, light and dark
                d.rectangle((x + k * 70, y + 220, x + k * 70 + w, y + 520), fill=(255, 255, 255))
                d.rectangle((x + 300 + k * 70, y + 220, x + 300 + k * 70 + w, y + 520), fill=(10, 10, 10))
    return np.asarray(im).astype(np.float32)


def letters(which):
    im = Image.new("RGB", (W, H), (58, 62, 70))
    d = ImageDraw.Draw(im)
    for row in range(3):
        for col in range(3):
            d.text(((col + 0.5) * W / 3, (row + 0.5) * H / 3), which, font=font(420), fill=(255, 255, 255), anchor="mm")
    return np.asarray(im).astype(np.float32)


def field(white):
    im = Image.new("RGB", (W, H), (255, 255, 255) if white else (0, 0, 0))
    d = ImageDraw.Draw(im)
    for col in range(13):
        x0 = round(col * W / 13)
        if col:
            d.rectangle((x0 - 3, 0, x0 + 3, H), fill=(128, 128, 128))
        for y in (90, H // 2, H - 90):
            d.text((x0 + W / 26, y), str(col + 1), font=font(110), fill=(128, 128, 128), anchor="mm")
    return np.asarray(im).astype(np.float32)


def zones(white):
    im = Image.new("RGB", (W, H), (255, 255, 255) if white else (0, 0, 0))
    d = ImageDraw.Draw(im)
    for row in range(3):
        for cell in range(3):
            x0, y0 = cell * W / 3, row * H / 3
            for k in range(13):
                x = x0 + (k + 0.5) * W / 39
                d.text((x, y0 + 60), str(k + 1), font=font(44 if k + 1 < 10 else 36), fill=(128, 128, 128), anchor="mm")
                if k:
                    d.rectangle((round(x0 + k * W / 39) - 1, y0, round(x0 + k * W / 39) + 1, y0 + H / 3), fill=(128, 128, 128))
            d.text((x0 + W / 6, y0 + H / 3 - 110), "ABC"[cell] + "123"[row], font=font(120), fill=(128, 128, 128), anchor="mm")
            d.rectangle((x0 + 4, y0 + 4, x0 + W / 3 - 4, y0 + H / 3 - 4), outline=(128, 128, 128), width=6)
    return np.asarray(im).astype(np.float32)


def black(lit):
    im = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(im)
    for col in range(5):
        x0 = round(col * W / 5)
        for row, colour in enumerate(((255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255))):
            if lit and col % 2 == 0:
                d.rectangle((x0, row * H // 4, x0 + W // 5 - 1, (row + 1) * H // 4 - 1), fill=colour)
    for col in range(5):      # the same in both eyes, small and at the edges
        for y in (34, H - 34):
            d.rectangle((col * W / 5 + W / 10 - 50, y - 34, col * W / 5 + W / 10 + 50, y + 34), fill=(0, 0, 0))
            d.text((col * W / 5 + W / 10, y), str(col + 1), font=font(54), fill=(128, 128, 128), anchor="mm")
    return np.asarray(im).astype(np.float32)


def hdr(top):
    """two rows, blue for one eye and black for the other, the other way round below: whichever eye is open sees a dark one. Two sides, 1 and 2, the
    split of src/hdr_eyes.h (kSplit)"""
    im = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, W, H // 2 - 1) if top else (0, H // 2, W, H), fill=(0, 0, 255))
    split = round(0.64 * W)
    d.rectangle((split - 12, 0, split + 12, H), fill=(0, 0, 0))
    d.rectangle((split - 3, 0, split + 3, H), fill=(128, 128, 128))
    d.rectangle((0, H // 2 - 130, W, H // 2 + 130), fill=(0, 0, 0))
    for x, n in ((0.46, "1"), (0.82, "2")):
        d.text((x * W, H / 2), n, font=font(190), fill=(150, 150, 150), anchor="mm")
    return np.asarray(im).astype(np.float32)


if "hdr" in sys.argv[2:]:
    views = [hdr(True), hdr(False)]
elif "black-left" in sys.argv[2:] or "black-right" in sys.argv[2:]:
    views = [black("black-right" in sys.argv[2:]), black("black-left" in sys.argv[2:])]
elif any(a.startswith("zones") for a in sys.argv[2:]):
    views = [zones("zones-right" in sys.argv[2:]), zones("zones-left" in sys.argv[2:])]
elif "phase-left" in sys.argv[2:] or "phase-right" in sys.argv[2:]:
    views = [field("phase-right" in sys.argv[2:]), field("phase-left" in sys.argv[2:])]
else:
    views = [letters(w) for w in "LR"] if "letters" in sys.argv[2:] else [eye(s) for s in (1, -1)]
halves = [v.reshape(H, W // 2, 2, 3).mean(2) for v in views]
Image.fromarray(np.concatenate(halves, 1).round().astype(np.uint8)).save(sys.argv[1])
