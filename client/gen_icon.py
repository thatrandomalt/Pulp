"""Build pulp.exe's icon (launcher/pulp.ico, several sizes) and FL's startup splash (engine/splash.png) from the
orange artwork. Usage: python gen_icon.py [source.png]   (default: <repo>/art/pulp.png, 2048 px, transparent;
Orange.svg rendered at 4x, the hairline seams between its traced triangles filled)

FL sizes its splash by the PNG's DPI tag: untagged (read as 96) it drew a 402 px image 2x on a 150% screen,
blurry; tagged 192 DPI like FL's own Title.png it draws it 1:1 there. So the splash is 804 px at 192 DPI: the
size it always had, from twice the pixels."""
from PIL import Image
import os, sys

here = os.path.dirname(os.path.abspath(__file__))
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "art", "pulp.png")

img = Image.open(src).convert("RGBA")
w, h = img.size
side = max(w, h)                       # pad to a square, centred
sq = Image.new("RGBA", (side, side), (0, 0, 0, 0))
sq.paste(img, ((side - w) // 2, (side - h) // 2))
sizes = [16, 24, 32, 48, 64, 128, 256]
ico = os.path.join(here, "launcher", "pulp.ico")
sq.save(ico, format="ICO", sizes=[(s, s) for s in sizes])
print("wrote", ico, "sizes", sizes)

art = img.crop(img.getchannel("A").point(lambda v: 255 if v > 8 else 0).getbbox())   # the orange alone, 804 px wide
splash = art.resize((804, round(art.height * 804 / art.width)), Image.LANCZOS)
out = os.path.join(here, "engine", "splash.png")
splash.save(out, dpi=(192, 192), optimize=True)
print("wrote", out, splash.size)
