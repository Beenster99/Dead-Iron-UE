"""The game's blasting, priming and painting side by side with the clip the person asked it to look like
(1 Dec 2026: "fine spray, dust buildup, beautiful surface being revealed"). Takes the screenshots the
blaster check writes (Tools/blaster_test.ps1 -Solo -Shots <folder>: DIBlasterTest's -DIBlasterShots) and
the clip, and makes one picture a stage: the game on the left, the clip's frame at the same stage on the
right (the clip only blasts, so the primer and paint stages are shown alone), and a contact sheet of all
of them.

    python3 Tools/workshop/compare_shots.py --shots <folder> --clip <clip.mp4> --out <folder>

Needs ffmpeg on the path (for the clip's frames) and Pillow.
"""
import argparse
import glob
import os
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

# Each stage of the game's shots, and the clip's moment for it (seconds into Reshine 2026.12.01): the rusty
# casting held up (8), the grit hitting it with its mist (12), half of it bright (20), the rust dust heaped
# on the mat (24), the bare casting turned round (43).
STAGES = [
    ("rust", "Rust, held up", 8.0),
    ("blasting", "Blasting: the spray and its mist", 12.0),
    ("blasting_half", "Half blasted: the bare steel coming up", 20.0),
    ("blasted", "Blasted all over", 43.0),
    ("priming", "Priming", None),
    ("primed", "Primed", None),
    ("painting", "Painting", None),
    ("painted", "Painted", None),
    ("pile", "What came off, on the floor", 24.0),
]
H = 540   # each half's height


def font(size):
    for f in ("DejaVuSans.ttf", "arial.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(f, size)
        except Exception:
            pass
    return ImageFont.load_default()


def frame(clip, at, tmp):
    out = os.path.join(tmp, "clip_%05.1f.png" % at)
    if not os.path.exists(out):
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-ss", str(at), "-i", clip, "-frames:v", "1", out], check=True)
    return Image.open(out).convert("RGB")


def fit(im):
    return im.resize((int(im.width * H / im.height), H), Image.LANCZOS)


def label(im, text, sub):
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, im.width, 34], fill=(0, 0, 0))
    d.text((10, 6), text, fill=(255, 255, 255), font=font(20))
    if sub:
        w = d.textlength(sub, font=font(16))
        d.text((im.width - w - 10, 9), sub, fill=(200, 200, 200), font=font(16))
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--shots", required=True)
    ap.add_argument("--clip", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    made = []
    with tempfile.TemporaryDirectory() as tmp:
        for key, title, at in STAGES:
            found = sorted(glob.glob(os.path.join(a.shots, "*_%s.png" % key)))
            if not found:
                print("compare_shots: no %s shot" % key)
                continue
            game = label(fit(Image.open(found[0]).convert("RGB")), title, "Dead Iron")
            if at is not None:
                clip = label(fit(frame(a.clip, at, tmp)), title, "the clip, %.0f s" % at)
                pair = Image.new("RGB", (game.width + clip.width + 8, H), (20, 20, 20))
                pair.paste(game, (0, 0))
                pair.paste(clip, (game.width + 8, 0))
            else:
                pair = game
            path = os.path.join(a.out, "compare_%s.jpg" % key)
            pair.save(path, quality=90)
            made.append(pair)
            print("compare_shots: %s" % path)
    if not made:
        print("compare_shots: FAIL, no shots in %s" % a.shots)
        sys.exit(1)
    # All of them down one sheet, at half size.
    w = max(m.width for m in made) // 2
    sheet = Image.new("RGB", (w, sum(m.height // 2 + 6 for m in made)), (20, 20, 20))
    y = 0
    for m in made:
        sheet.paste(m.resize((m.width // 2, m.height // 2), Image.LANCZOS), (0, y))
        y += m.height // 2 + 6
    path = os.path.join(a.out, "compare_all.jpg")
    sheet.save(path, quality=88)
    print("compare_shots: PASS, %d stages -> %s" % (len(made), path))


if __name__ == "__main__":
    main()
