#!/bin/sh
# Zeitmessung fuer den Bericht. Baut den Raytracer im Release-Modus und misst jede
# Konfiguration mehrfach auf der Testszene. Kamera und Licht legt das Programm selbst
# aus der Szene fest, sie sind fuer alle Messungen gleich.
#
# Aufruf aus dem Wurzelverzeichnis des Projekts:  sh bericht/messung/messen.sh [laeufe] [aufgabe1|aufgabe2|alles]
# Ergebnis: bericht/messung/messungen.csv (eine Zeile je Lauf), die Bilder in bericht/bilder/ und die Auswertung
# des k-d-Baums (baum.csv, ebenen.csv, skalierung.csv, auswahl.csv, kosten.csv, heat_*.bin) in bericht/messung/.
# Ein Teil ersetzt nur seine eigenen Zeilen in messungen.csv. Aufgabe 1 dauert rund 45 Minuten, Aufgabe 2 rund 30.
# Die Abbildungen zum Baum erzeugt abbildungen.py mit Pillow (pip install pillow).

set -e
RUNS=${1:-3}
PART=${2:-alles}
# Argumente pruefen, bevor Zeilen aus der CSV-Datei entfernt werden
case "$RUNS" in
    ''|*[!0-9]*|0) echo "Aufruf: sh bericht/messung/messen.sh [laeufe >= 1] [aufgabe1|aufgabe2|alles]"; exit 1 ;;
esac
case "$PART" in
    aufgabe1|aufgabe2|alles) ;;
    *) echo "Aufruf: sh bericht/messung/messen.sh [laeufe >= 1] [aufgabe1|aufgabe2|alles]"; exit 1 ;;
esac
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT="$ROOT/bericht/messung"
BUILD="$OUT/build"
SCENE="$ROOT/scenes/teapot_n_glass/teapot_n_glass.obj"
CSV="$OUT/messungen.csv"
IMG="$ROOT/bericht/bilder"
HEADER="verfahren,breite,hoehe,samples,lauf,laden_ms,rendern_ms,primaer,folge,schatten,tests,struktur,blatt,bauen_ms,treffer,boxen,aufgabe"

cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build "$BUILD" --target raytracer -j > /dev/null
cmake --build "$BUILD" --target baumstatistik -j > /dev/null
BIN="$OUT/raytracer.bin"
cp "$BUILD/raytracer" "$BIN"   # eigene Kopie, damit ein neuer Build die laufende Messung nicht stoert

# behaelt in der CSV-Datei nur die Zeilen der anderen Aufgabe
[ -f "$CSV" ] || echo "$HEADER" > "$CSV"
drop_rows() {
    awk -F, -v keep="$1" 'NR == 1 || $NF != keep' "$CSV" > "$CSV.tmp"
    mv "$CSV.tmp" "$CSV"
}

# misst eine Konfiguration: aufgabe struktur verfahren breite hoehe samples [blattgroesse]
measure() {
    task=$1; accel=$2; method=$3; w=$4; h=$5; s=$6; leaf=${7:-}
    flags="--accel $accel"
    [ "$method" = "badouel" ] && flags="$flags --badouel"
    [ -n "$leaf" ] && flags="$flags --leaf $leaf"
    # Bilder von Aufgabe 1 behalten ihre Namen, die von Aufgabe 2 nennen zusaetzlich die Suchstruktur
    if [ "$task" = 1 ]; then name="${method}_${w}x${h}_s${s}"; else name="${method}_${accel}${leaf:+_leaf$leaf}_${w}x${h}_s${s}"; fi
    img="$OUT/tmp_$name.bmp"
    for run in $(seq 1 "$RUNS"); do
        log=$("$BIN" "$SCENE" -w "$w" -h "$h" -s "$s" $flags -o "$img")
        load=$(echo "$log" | sed -n 's/^TIME: load \(.*\) ms$/\1/p')
        build=$(echo "$log" | sed -n 's/^TIME: build \(.*\) ms$/\1/p')
        render=$(echo "$log" | sed -n 's/^TIME: render \(.*\) ms$/\1/p')
        stats=$(echo "$log" | sed -n 's/^STATS: primary \(.*\), secondary \(.*\), shadow \(.*\), tests \(.*\), hits \(.*\), boxes \(.*\)$/\1,\2,\3,\4,\5,\6/p')
        primary=$(echo "$stats" | cut -d, -f1-4); hits=$(echo "$stats" | cut -d, -f5); boxes=$(echo "$stats" | cut -d, -f6)
        echo "$method,$w,$h,$s,$run,$load,$render,$primary,$accel,$leaf,${build:-0},$hits,$boxes,$task" >> "$CSV"
        echo "$task $name Lauf $run: $render ms"
    done
    mv "$img" "$OUT/$name.bmp"
}

# Aufwaermlauf, wird nicht gespeichert
"$BIN" "$SCENE" -w 160 -h 120 --accel brute -o "$OUT/tmp_warmup.bmp" > /dev/null
rm -f "$OUT/tmp_warmup.bmp"

if [ "$PART" = alles ] || [ "$PART" = aufgabe1 ]; then
    drop_rows 1

    # Vergleich der Schnittverfahren und Abhaengigkeit von der Aufloesung, Brute-Force-Suche
    for res in "160 120" "320 240" "640 480"; do
        set -- $res
        measure 1 brute mt "$1" "$2" 1
        measure 1 brute badouel "$1" "$2" 1
    done

    # Abhaengigkeit von der Anzahl der Sehstrahlen pro Pixel
    for s in 4 8 16; do
        measure 1 brute mt 320 240 "$s"
    done

    # Bilder fuer den Bericht (nur einmal, gehoeren nicht zur Zeitmessung)
    "$BIN" "$SCENE" -w 640 -h 480 -s 4 --accel brute -o "$OUT/mt_640x480_s4.bmp" > /dev/null
    sips -s format png "$OUT/mt_640x480_s4.bmp" --out "$IMG/mt_640x480_s4.png" > /dev/null
    # Ausschnitt um den Glastopf mit einem und mit vier Sehstrahlen je Pixel
    sips -s format png -c 150 200 --cropOffset 290 220 "$OUT/mt_640x480_s1.bmp" --out "$IMG/ausschnitt_s1.png" > /dev/null
    sips -s format png -c 150 200 --cropOffset 290 220 "$OUT/mt_640x480_s4.bmp" --out "$IMG/ausschnitt_s4.png" > /dev/null
fi

if [ "$PART" = alles ] || [ "$PART" = aufgabe2 ]; then
    drop_rows 2

    # Vergleich der Suchstrukturen bei 1024 x 768 Pixeln und einem Sehstrahl je Pixel
    for accel in brute middle median sah; do
        measure 2 "$accel" mt 1024 768 1
    done

    # Die Zeit mit 16 Sehstrahlen je Pixel, wie in der Aufgabenstellung verlangt
    for accel in median sah; do
        measure 2 "$accel" mt 1024 768 16
    done

    # Einfluss der Blattgroesse, bei sah entscheiden die Kosten
    for leaf in 1 2 4 8 16 32 64; do
        measure 2 middle mt 1024 768 1 "$leaf"
        measure 2 median mt 1024 768 1 "$leaf"
    done

    # Abhaengigkeit von der Aufloesung
    for res in "320 240" "640 480" "1920 1080"; do
        set -- $res
        [ "$1" != 1920 ] && measure 2 brute mt "$1" "$2" 1
        measure 2 median mt "$1" "$2" 1
        measure 2 sah mt "$1" "$2" 1
    done

    # Badouel mit k-d-Baum
    measure 2 median badouel 1024 768 1

    # Auswertung des Baums: Kennzahlen, Ebenen, Skalierung mit der Dreieckszahl, Auswahl des Medians, Rohdaten der Heatmaps
    "$BUILD/baumstatistik" "$SCENE" "$OUT" > /dev/null
    python3 -I "$OUT/abbildungen.py"
fi

# Bildvergleich beider Aufgaben (bildvergleich.csv und bildvergleich_baum.csv), nach jedem Teil
python3 -I "$OUT/bildvergleich.py"

echo "fertig: $CSV"
