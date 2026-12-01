# Raytracer

Whitted-Raytracer in C++20 für die Rechnerübung zur Vorlesung Optimierung (HKA, Prof. Dr. Christian Pape). Der Raytracer liest Szenen im Wavefront-Format (`.obj` und `.mtl`), berechnet Schatten, Spiegelung und Brechung und schreibt das Bild als BMP-Datei. Für Dreiecke stehen zwei Schnitttests zur Wahl: Möller-Trumbore (Voreinstellung) und Badouel. Die Suche nach dem Schnittpunkt kann alle Objekte testen (Brute Force) oder einen k-d-Baum nutzen, der mit der Mitte, dem Median oder der Surface Area Heuristic geteilt wird.

## Bauen

Voraussetzungen sind CMake ab 3.10 und ein C++20-Compiler. Die Unit-Tests werden nur gebaut, wenn GoogleTest installiert ist.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build -j
```

Ohne Angabe von `CMAKE_BUILD_TYPE` wird ebenfalls im Release-Modus gebaut.

## Aufruf

```
raytracer [szene.obj] [-w breite] [-h hoehe] [-s sehstrahlen] [-d tiefe] [--badouel] [--accel verfahren] [--leaf n] [-o ausgabe.bmp]
```

| Parameter | Bedeutung | Voreinstellung |
|---|---|---|
| `szene.obj` | Wavefront-Datei der Szene. Die `.mtl`-Datei wird über `mtllib` relativ zur `.obj` gefunden. Ohne Datei wird eine Box aus Kugeln gerendert. | Box aus Kugeln |
| `-w breite` | Breite des Bildes in Pixeln | 1280 |
| `-h hoehe` | Höhe des Bildes in Pixeln | 720 |
| `-s sehstrahlen` | Sehstrahlen je Pixel. Bei mehr als einem liegen die Strahlen an zufälligen Stellen im Pixel und ihre Farben werden gemittelt (Kantenglättung). | 1 |
| `-d tiefe` | Höchste Rekursionstiefe für Spiegelung und Brechung | 5 |
| `--badouel` | Dreiecke mit Badouel statt mit Möller-Trumbore schneiden | Möller-Trumbore |
| `--accel verfahren` | Suche nach dem Schnittpunkt: `brute` testet alle Objekte, `middle`, `median` und `sah` bauen einen k-d-Baum, dessen Trennebene in der Mitte der längsten Achse, am Median der Objektmittelpunkte oder nach der Surface Area Heuristic liegt | `median` |
| `--leaf n` | Anzahl Objekte, bis zu der ein Knoten des k-d-Baums nicht mehr geteilt wird. Bei `sah` entscheiden die Kosten. | 16 |
| `-o ausgabe.bmp` | Name der Ausgabedatei | `raytracer.bmp` |

Breite, Höhe, Sehstrahlen, Tiefe und Blattgröße müssen mindestens 1 sein und die BMP-Datei muss unter 4 GiB bleiben, sonst bricht das Programm mit einer Meldung ab. Ein unbekannter Parameter gibt die Aufrufzeile aus.

Bei einer Wavefront-Szene legt das Programm Kamera und Punktlicht selbst aus dem Quader um alle Dreiecke fest. Die Kamera blickt von der Seite mit negativem *z* aus 30° Höhe mit 40° Öffnungswinkel auf die Mitte der Szene. Das Licht steht über der Szene, etwas seitlich und zur Kamera hin versetzt. Kamera und Licht hängen damit nur von der Szene ab und sind bei allen Messungen gleich.

### Beispiele

Testszene in 320 × 240 Pixeln, wie in der Referenzmessung des Berichts:

```bash
./build/raytracer scenes/teapot_n_glass/teapot_n_glass.obj -w 320 -h 240 -o teapot.bmp
```

Dieselbe Szene mit Brute-Force-Suche statt k-d-Baum und mit Badouel:

```bash
./build/raytracer scenes/teapot_n_glass/teapot_n_glass.obj -w 320 -h 240 --accel brute --badouel -o teapot_badouel.bmp
```

640 × 480 Pixel mit vier Sehstrahlen je Pixel:

```bash
./build/raytracer scenes/teapot_n_glass/teapot_n_glass.obj -w 640 -h 480 -s 4 -o teapot_aa.bmp
```

### Ausgabe

Neben dem Fortschritt gibt das Programm Zeiten und Zähler aus. Das Messskript liest diese Zeilen aus.

```
TIME: load 22.5 ms
DEBUG: camera (0.000, 8.470, -12.021), look at (0.000, 1.529, 0.000), light (1.356, 6.955, -2.713)
TIME: build 6.6 ms
TREE: objects 18032, nodes 1139, leaves 554, depth 11, spanning 12074, largest leaf 30
TIME: render 391.3 ms
STATS: primary 76800, secondary 20988, shadow 37246, tests 32522155, hits 73867, boxes 3267066
DEBUG: Image saved as teapot.bmp
```

`TIME: load` ist die Zeit für das Einlesen der Szene, `TIME: build` die für den Aufbau des k-d-Baums und `TIME: render` die für das Rendern ohne Schreiben der Datei. `TREE` beschreibt den Baum: Objekte, Knoten, Blätter, Ebenen, Objekte in inneren Knoten (`spanning`, sie berühren eine Trennebene) und das größte Blatt. `STATS` zählt Primärstrahlen, Folgestrahlen aus Spiegelung und Brechung, Schattenstrahlen, alle Schnitttests zwischen Strahl und Objekt, dabei gefundene Schnittpunkte (`hits`) und Slab-Tests mit den Boxen des Baums (`boxes`). Mit `--accel brute` entfallen `build`, `TREE` und die Boxtests.

## Wavefront-Import

Gelesen werden `v`, `vn`, `f`, `mtllib` und `usemtl`. Flächen dürfen in den Formen `v`, `v/vt`, `v//vn` und `v/vt/vn` angegeben sein, auch mit negativen Indizes. Polygone werden in Dreiecke zerlegt. Das Schnittverfahren (`--badouel`) wird beim Einlesen festgelegt, jedes Dreieck ist danach ein Objekt der passenden Unterklasse. Aus der Materialdatei werden diese Werte ausgewertet:

| Wert | Wirkung |
|---|---|
| `Ka` | ambiente Farbe, gilt überall (Voreinstellung 0,1) |
| `Kd` | diffuse Farbe nach Lambert |
| `Ks` | Stärke des Glanzlichts nach Phong und Gewicht des gespiegelten Strahls |
| `Ns` | Exponent des Glanzlichts |
| `d` | Deckkraft der Oberfläche: `Ka`, `Kd` und Glanzlicht zählen mit `d`, der gebrochene Strahl mit `1 - d`. `d -halo` wird wie `d` gelesen. |
| `Tr` | durchsichtiger Anteil, also `1 - d`. Stehen `d` und `Tr` beide da, gilt die letzte Zeile. |
| `Ni` | Brechungsindex (Voreinstellung 1,5) |

`illum` wird nicht ausgewertet. Ob ein Material spiegelt, ergibt sich allein aus `Ks`.

## Tests

Jede Testdatei ist ein eigenes Programm mit GoogleTest: `math_test`, `median_of_medians_test`, `geometry_test`, `bounding_box_test`, `scene_test`, `kd_tree_test`, `render_test`, `obj_loader_test` und `bmp_test`. Alle zusammen:

```bash
cd build && ctest
```

Einzelne Programme lassen sich direkt starten, etwa `./build/kd_tree_test`.

## Messungen und Bericht

Das Skript `bericht/messung/messen.sh` baut den Raytracer im Release-Modus und misst alle Konfigurationen des Berichts auf der Testszene. Das erste Argument ist die Zahl der Läufe je Konfiguration (Voreinstellung 3), das zweite der Teil: `aufgabe1`, `aufgabe2` oder `alles` (Voreinstellung). Ein Teil ersetzt nur seine eigenen Zeilen in `bericht/messung/messungen.csv`. Die BMP-Bilder landen in `bericht/messung/`, die PNG-Bilder für den Bericht in `bericht/bilder/`. Für Aufgabe 2 schreibt das Hilfsprogramm `baumstatistik` die Kennzahlen des Baums in weitere CSV-Dateien. Aufgabe 1 dauert rund 45 Minuten, Aufgabe 2 rund 30. Gebraucht werden außerdem Python 3 mit Pillow und `sips` (macOS). Der Mac darf während der Messung nicht einschlafen, etwa mit `caffeinate -ims`.

```bash
caffeinate -ims sh bericht/messung/messen.sh 3 alles
```

Der Bericht ist mit Typst gesetzt und berechnet seine Tabellen beim Setzen aus den CSV-Dateien in `bericht/messung/`. Die Klassendiagramme stehen als PlantUML in `bericht/uml/` und werden mit `plantuml -tsvg bericht/uml/*.puml` erzeugt.

```bash
typst compile bericht/main.typ bericht/bericht.pdf
```

## Aufbau

| Verzeichnis | Inhalt |
|---|---|
| `math/` | Vektorklasse `Vector<F, N>`, Farben und die Auswahl des Medians nach dem Median-of-Medians-Verfahren |
| `geometry/` | Strahl, Kugel, Dreieck und Box mit ihren Schnitttests (aus dem Labor) sowie `BoundingBox` mit dem Slab-Test |
| `scene/` | `Scene` mit Objekten, Materialien und Lichtquellen sowie den Suchen `nearest_hit` und `any_hit`. Objekte sind Unterklassen von `SceneObject`, die Schnittverfahren `MoellerTrumboreTriangle` und `BadouelTriangle` überschreiben `intersects`. `KDTree` beschleunigt beide Suchen. |
| `render/` | `Camera` (Sehstrahl je Bildstelle), `Shader` (Beleuchtung nach Whitted, Rekursion) und `Renderer` (Schleife über die Pixel) |
| `io/` | Wavefront-Import und BMP-Ausgabe |
| `scenes/` | Testszene `teapot_n_glass` |
| `bericht/` | Projektbericht, Messskript und Klassendiagramm (`bericht/uml/klassen.puml`) |
