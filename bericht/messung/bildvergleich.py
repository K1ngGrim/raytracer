# Vergleicht die Bilder je Aufloesung und schreibt bildvergleich.csv (beide Schnittverfahren, Aufgabe 1) und
# bildvergleich_baum.csv (Brute Force gegen die k-d-Baeume, Aufgabe 2). Es werden nur vorhandene Paare verglichen.
# Aufruf aus bericht/messung:  python3 -I bildvergleich.py
import struct, sys, os

here = os.path.dirname(os.path.abspath(__file__))

def load(path):
    b = open(path, 'rb').read()
    off = struct.unpack_from('<I', b, 10)[0]
    w, h = struct.unpack_from('<ii', b, 18)
    row = (w * 3 + 3) & ~3
    px = {}
    for y in range(h):
        for x in range(w):
            i = off + (h - 1 - y) * row + x * 3
            px[(x, y)] = (b[i + 2], b[i + 1], b[i])
    return w, h, px

def compare(path_a, path_b):
    _, _, a = load(path_a)
    _, _, b = load(path_b)
    diff = [(k, max(abs(p - q) for p, q in zip(a[k], b[k]))) for k in a if a[k] != b[k]]
    small = sum(1 for _, d in diff if d <= 1)
    return diff, small

def exists(name):
    return os.path.exists(os.path.join(here, name))

# Aufgabe 1: Moeller-Trumbore gegen Badouel
if all(exists(f"{v}_{w}x{h}_s1.bmp") for w, h in ((160, 120), (320, 240), (640, 480)) for v in ("mt", "badouel")):
    lines = ["breite,hoehe,pixel,klein"]
    for w, h in ((160, 120), (320, 240), (640, 480)):
        diff, small = compare(os.path.join(here, f"mt_{w}x{h}_s1.bmp"), os.path.join(here, f"badouel_{w}x{h}_s1.bmp"))
        lines.append(f"{w},{h},{len(diff)},{small}")
        big = [(k, d) for k, d in diff if d > 1]
        print(f"{w}x{h}: {len(diff)} Pixel, {small} mit max. 1 Stufe; groessere Abweichungen:", file=sys.stderr)
        for k, d in sorted(big)[:40]:
            print(f"   {k} max {d}", file=sys.stderr)
    open(os.path.join(here, "bildvergleich.csv"), "w").write("\n".join(lines) + "\n")

# Aufgabe 2: Brute Force gegen die Suchstrukturen bei 1024 x 768 und einem Sehstrahl je Pixel
reference = "mt_brute_1024x768_s1.bmp"
if exists(reference):
    lines = ["struktur,pixel,klein"]
    for accel in ("middle", "median", "sah"):
        name = f"mt_{accel}_1024x768_s1.bmp"
        if exists(name):
            diff, small = compare(os.path.join(here, reference), os.path.join(here, name))
            lines.append(f"{accel},{len(diff)},{small}")
            print(f"1024x768 {accel}: {len(diff)} Pixel verschieden, {small} mit max. 1 Stufe", file=sys.stderr)
    # Badouel mit Baum gegen Moeller-Trumbore mit Baum
    if exists("badouel_median_1024x768_s1.bmp") and exists("mt_median_1024x768_s1.bmp"):
        diff, small = compare(os.path.join(here, "mt_median_1024x768_s1.bmp"), os.path.join(here, "badouel_median_1024x768_s1.bmp"))
        lines.append(f"badouel,{len(diff)},{small}")
        print(f"1024x768 badouel/median gegen mt/median: {len(diff)} Pixel verschieden, {small} mit max. 1 Stufe", file=sys.stderr)
    open(os.path.join(here, "bildvergleich_baum.csv"), "w").write("\n".join(lines) + "\n")
