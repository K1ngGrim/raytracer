# Erzeugt die Abbildungen zum k-d-Baum aus den Rohdaten von baumstatistik: Heatmaps der Schnitttests je Pixel
# (heat_*.bin) und die Boxen der obersten Ebenen in Aufsicht (boxen.csv). Pillow wird gebraucht (pip install pillow).
# Aufruf aus bericht/messung:  python3 -I abbildungen.py
import array, csv, os
from PIL import Image, ImageDraw

here = os.path.dirname(os.path.abspath(__file__))
images = os.path.join(here, "..", "bilder")
W, H = 640, 480

# Farbverlauf von dunkel ueber violett und orange nach hellgelb, fuer log10 der Anzahl Tests
STOPS = [(0.0, (12, 8, 38)), (0.25, (84, 18, 104)), (0.5, (189, 55, 84)), (0.75, (249, 142, 8)), (1.0, (252, 255, 164))]

def color(t):
    t = min(1.0, max(0.0, t))
    for (a, ca), (b, cb) in zip(STOPS, STOPS[1:]):
        if t <= b:
            f = (t - a) / (b - a)
            return tuple(int(round(x + (y - x) * f)) for x, y in zip(ca, cb))
    return STOPS[-1][1]

# gleiche Skala fuer alle Heatmaps: log10 der Tests von 1 bis 18032 (alle Dreiecke)
import math
LOW, HIGH = 0.0, math.log10(18032)

for name in ("middle", "median", "sah"):
    path = os.path.join(here, f"heat_{name}.bin")
    if not os.path.exists(path):
        continue
    values = array.array("I")
    values.frombytes(open(path, "rb").read())
    image = Image.new("RGB", (W, H))
    image.putdata([color((math.log10(max(v, 1)) - LOW) / (HIGH - LOW)) for v in values])
    image.save(os.path.join(images, f"heat_{name}.png"))

# Boxen der Knoten bis Ebene 6 in Aufsicht (x nach rechts, z nach oben), eine Teilung je Ebene
boxen = list(csv.DictReader(open(os.path.join(here, "boxen.csv"))))
for name in ("median", "sah"):
    rows = [r for r in boxen if r["strategie"] == name]
    if not rows:
        continue
    xs = [float(r["minx"]) for r in rows] + [float(r["maxx"]) for r in rows]
    zs = [float(r["minz"]) for r in rows] + [float(r["maxz"]) for r in rows]
    x0, x1, z0, z1 = min(xs), max(xs), min(zs), max(zs)
    size = 640
    scale = (size - 20) / max(x1 - x0, z1 - z0)
    image = Image.new("RGB", (size, size), (255, 255, 255))
    draw = ImageDraw.Draw(image)
    for r in sorted(rows, key=lambda r: int(r["ebene"])):
        level = int(r["ebene"])
        shade = int(30 + level * 30)
        corners = [(10 + (float(r["minx"]) - x0) * scale, size - 10 - (float(r["maxz"]) - z0) * scale),
                   (10 + (float(r["maxx"]) - x0) * scale, size - 10 - (float(r["minz"]) - z0) * scale)]
        draw.rectangle(corners, outline=(shade, shade, 255 if level < 3 else 160), width=2 if level < 2 else 1)
    image.save(os.path.join(images, f"boxen_{name}.png"))
