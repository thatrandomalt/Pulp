"""Build pulp.exe's icon (launcher/pulp.ico, several sizes) and FL's startup splash (engine/splash.png) from the
orange artwork. Usage: python gen_icon.py [source.png]   (default: <repo>/art/pulp.png, 1024 px, transparent;
rendered from Orange.svg with the hairline seams between its traced triangles filled)"""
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

art = img.crop(img.getchannel("A").point(lambda v: 255 if v > 8 else 0).getbbox())   # the orange alone, 402 px wide
splash = art.resize((402, round(art.height * 402 / art.width)), Image.LANCZOS)
out = os.path.join(here, "engine", "splash.png")
splash.save(out, optimize=True)
print("wrote", out, splash.size)
