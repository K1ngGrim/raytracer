# Erzeugt die Heatmaps der Schnitttests je Pixel aus den Rohdaten von baumstatistik (heat_*.bin).
# Pillow wird gebraucht (pip install pillow).
# Aufruf aus bericht/messung:  python3 -I abbildungen.py
import array, os
from PIL import Image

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
