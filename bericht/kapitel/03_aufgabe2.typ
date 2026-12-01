#import "../daten.typ": *
#import "@preview/zero:0.4.0": ztable

// Auswertung des k-d-Baums aus messung/baumstatistik.cc und messung/bildvergleich.py
#let baum = csv("../messung/baum.csv", row-type: dictionary)
#let ebenen = csv("../messung/ebenen.csv", row-type: dictionary)
#let skalierung = csv("../messung/skalierung.csv", row-type: dictionary)
#let auswahl = csv("../messung/auswahl.csv", row-type: dictionary)
#let kosten = csv("../messung/kosten.csv", row-type: dictionary).first()
#let bildvergleich-baum = csv("../messung/bildvergleich_baum.csv", row-type: dictionary)

// Kennzahlen eines gebauten Baums (Strategie, Blattgroesse, Feld aus baum.csv)
#let bz(strategie, blatt, feld) = {
  let zeile = baum.find(r => r.strategie == strategie and r.blatt == str(blatt))
  float(zeile.at(feld))
}
#let strahlen2(st, w, h, s) = zaehler2(st, "mt", w, h, s, "primaer") + zaehler2(st, "mt", w, h, s, "folge") + zaehler2(st, "mt", w, h, s, "schatten")
#let tests2(st, w, h, s) = zaehler2(st, "mt", w, h, s, "tests")
#let je-strahl(st, w, h, s) = tests2(st, w, h, s) / strahlen2(st, w, h, s)
#let ref2 = zeit2("brute", "mt", 1024, 768, 1)
#let faktor(st) = ref2 / zeit2(st, "mt", 1024, 768, 1)
#let skal(st, n) = float(skalierung.find(r => r.strategie == st and r.dreiecke == str(n)).tests_je_strahl)
#let wurzel(st) = int(ebenen.find(r => r.strategie == st and r.ebene == "0").objekte)

= Aufgabe 2: k-d-Baum <sec:aufgabe2>

Die zweite Aufgabe ersetzt die Brute-Force-Suche durch einen k-d-Baum @bentley1975. Er teilt den Raum rekursiv mit achsenparallelen Ebenen, sodass ein Strahl nur noch die Dreiecke in den Teilen des Raums prüft, die er durchläuft. Gebaut wird der Baum für alle Dreiecke auf einmal. Die Trennebene liegt in der Mitte der längsten Achse wie im Aufgabenblatt, am Median der Dreiecke wie in der Aufgabenstellung oder als Erweiterung dort, wo die Surface Area Heuristic @macdonald1990 die geringsten Kosten schätzt. Shader, Renderer und die Schnitttests bleiben unverändert.

== Programmentwurf <sec:entwurf2>

Drei Module kommen hinzu. `geometry/bounding_box` enthält die Klasse `BoundingBox` mit dem Slab-Test, `math/median_of_medians.h` die Auswahl des Medians und `scene/kd_tree` die Klasse `KDTree` (@abb:baum). `Scene` besitzt den Baum als optionales Objekt, das `build_kd_tree` aus allen Objekten baut. Solange er existiert, fragen `nearest_hit` und `any_hit` den Baum, sonst durchsuchen sie wie bisher alle Objekte. Dazu liefert jedes `SceneObject` über die neue Methode `bounds` seine Box. Ein Knoten speichert seine Box, Achse und Lage der Trennebene, die beiden Teilbäume und eine Liste von Objekten mit einer eigenen Box. Er belegt 96 Byte. Der Baum mit Median braucht damit #z(bz("median", 16, "knoten") * 96 / 1000, stellen: 0) kB für die Knoten und #z(dreiecke * 8 / 1000, stellen: 0) kB für die Zeiger in den Listen, zusammen rund ein Zehntel der 2,5 MB der Dreiecke. Die Option `--accel` wählt zwischen `brute`, `middle`, `median` und `sah`, die Option `--leaf` die Blattgröße, die bei SAH ohne Wirkung ist. Voreingestellt sind Median und Blattgröße 16.

#figure(
  image("../uml/baum.svg", width: 88%),
  caption: [Klassendiagramm des k-d-Baums (`uml/baum.puml`)],
) <abb:baum>

== Aufbau des Baums <sec:aufbau>

Jeder Knoten berechnet zuerst die Box um seine Objekte. Hat er mehr Objekte als die Blattgröße, legt die Strategie die Trennebene fest. Ein Objekt, dessen Box ganz links der Ebene liegt, geht an den linken Teilbaum, eines ganz rechts an den rechten. Alle übrigen berühren oder durchstoßen die Ebene und bleiben in der Liste des Knotens. Das entspricht dem Aufgabenblatt, wo ein Dreieck am Knoten hängt, wenn Eckpunkte in beiden Hälften liegen. Jedes Objekt steht damit in genau einer Liste. Die Rekursion endet, wenn die Teilung kein Objekt abspaltet oder die Tiefe 32 erreicht ist.

Der Median teilt die längste Achse am Median der Mittelpunkte der Objekte, sodass beide Hälften ungefähr gleich viele Objekte erhalten. Bestimmt wird er mit dem Median-of-Medians-Verfahren @blum1973, das auch im ungünstigsten Fall nur lineare Zeit braucht. Es wählt den Median der Mediane von Fünfergruppen als Pivotelement und teilt die Folge in die Bereiche kleiner, gleich und größer. Der mittlere Bereich ist nötig, weil viele Dreiecke der Platte auf einer Achse denselben Mittelpunkt haben. Für #num("1000000") Zahlen braucht es #z(float(auswahl.last().median_of_medians_us) / 1000, stellen: 1) ms gegenüber #z(float(auswahl.last().nth_element_us) / 1000, stellen: 1) ms mit `std::nth_element`, was beim Aufbau keine Rolle spielt. Die Strategie Mitte halbiert dagegen den Raumbereich, den ein Knoten von seinem Elternknoten erbt, und lässt bei ungleich verteilten Objekten viele Teilungen leer.

SAH schätzt für eine Ebene die Kosten eines Strahls, der den Knoten trifft. Der Strahl durchläuft den Knoten, testet die Objekte der Liste und besucht jeden Teilbaum mit einer Wahrscheinlichkeit, die dem Verhältnis der Oberfläche seiner Box zur Oberfläche des Knotens entspricht. Je Achse werden 15 gleichmäßig verteilte Ebenen zwischen dem kleinsten und dem größten Mittelpunkt geprüft. Ein Durchlauf kostet halb so viel wie ein Dreieckstest, was dem gemessenen Verhältnis von #z(float(kosten.verhaeltnis), stellen: 2) entspricht (@sec:messung2). Der Knoten wird nur geteilt, wenn die beste Ebene billiger ist als ein Blatt. Die Blattgröße spielt bei SAH keine Rolle, ein Knoten mit höchstens zwei Objekten bleibt immer ein Blatt.

== Suche im Baum <sec:suche>

Der Slab-Test @kay1986 schneidet den Strahl mit den drei Paaren paralleler Seiten einer Box. Er trifft die Box, wenn sich die drei Abschnitte und der Abschnitt bis zum bisher nächsten Treffer überlappen. Ein Teilbaum, den der Strahl erst hinter diesem Treffer erreicht, entfällt damit ebenso. Der Kehrwert der Richtung wird einmal je Strahl berechnet, sodass ein Test ohne Division auskommt. Das Ende des Abschnitts wird um den möglichen Rundungsfehler vergrößert @pharr2023, damit ein Treffer genau auf einer Seite nicht verloren geht.

#figure(
  caption: [Suche nach dem nächsten Treffer (`scene/kd_tree.cc`, gekürzt)],
  text(size: 8pt)[
```cpp
if (!node.box.intersects(ray.origin, inverse, nearest_t, t_enter)) return;   // Box verfehlt oder hinter Treffer
const Node *first = node.left.get(), *second = node.right.get();
if (ray.direction.vector[node.axis] < 0.f) std::swap(first, second);        // vorderen Teilbaum zuerst
if (first)  nearest_in(*first,  ray, inverse, nearest_t, result, nearest, counters);
if (second) nearest_in(*second, ray, inverse, nearest_t, result, nearest, counters);
if (inner && !node.list_box.intersects(ray.origin, inverse, nearest_t, t_enter)) return;   // inner: hat Teilbaeume
for (const SceneObject *object : node.objects)                              // Liste des Knotens zuletzt
    if (object->intersects(ray, context) && context.t > 0.f && context.t < nearest_t) {
        nearest_t = context.t; result = context; nearest = object;
    }
```
  ],
) <lst:suche>

Die Suche beginnt an der Wurzel (@lst:suche). Trifft der Strahl die Box eines Knotens, durchsucht sie zuerst den Teilbaum, den der Strahl zuerst durchläuft, dann den anderen und zuletzt die Liste des Knotens. Hat der vordere Teilbaum einen Treffer gebracht, scheitert der hintere meist am Slab-Test. In den Listen der inneren Knoten stehen beim Median zwei Drittel aller Dreiecke, darunter die langen Dreiecke der Bodenplatte. Eine eigene Box nur um jede Liste spart ihre Tests für alle Strahlen, die sie verfehlen. In einer früheren Fassung ohne diese Box prüfte ein Primärstrahl beim Median rund 700 Dreiecke, aktuell sind es 132. Der Schattentest `any_hit` arbeitet gleich mit dem Abstand zum Licht als Grenze und bricht beim ersten Treffer ab.

== Korrektheit und Bildergebnisse <sec:korrektheit2>

Für den Baum kamen 53 Unit-Tests hinzu, insgesamt sind es aktuell 177. Ein Teil prüft, dass der Baum für alle drei Strategien und die Blattgrößen 1, 4 und 16 dasselbe findet wie die Brute-Force-Suche. Verwendet werden zufällige Dreiecke und Strahlen, achsenparallele Strahlen, Strahlen entlang einer gemeinsamen Kante, flache Dreiecke in einer Ebene, identische Dreiecke und ein Dreieck, das die Trennebene überspannt. Die übrigen prüfen den Slab-Test und den Median gegen das Sortieren. #if ("middle", "median", "sah").all(st => bildvergleich-baum.find(r => r.struktur == st).pixel == "0") [Die Bilder bei 1024 × 768 Pixeln sind mit allen drei Strategien pixelgenau gleich dem Bild der Brute-Force-Suche.] else [Die Bilder bei 1024 × 768 Pixeln weichen mit Baum in einzelnen Pixeln vom Bild der Brute-Force-Suche ab.]

#figure(
  grid(
    columns: 3,
    gutter: 6pt,
    image("../bilder/heat_middle.png", width: 100%),
    image("../bilder/heat_median.png", width: 100%),
    image("../bilder/heat_sah.png", width: 100%),
    [(a) Mitte], [(b) Median], [(c) SAH],
  ),
  caption: [Schnitttests je Primärstrahl bei 640 × 480 Pixeln, logarithmisch von dunkel (0 oder 1~Test) bis hellgelb (#num(str(dreiecke))~Tests)],
) <abb:heat>

@abb:heat zeigt die Schnitttests je Primärstrahl. Bei Brute Force wäre jedes Pixel hellgelb. Rund 60 % der Primärstrahlen verfehlen die Box der Wurzel und brauchen keinen Test. Auf den Objekten prüft ein Primärstrahl beim Median im Mittel 328 Dreiecke und höchstens 1074, bei SAH im Mittel 162. Am hellsten sind die Ränder von Kanne und Töpfen, wo viele kleine Dreiecke dicht liegen, und die Bodenplatte, deren lange Dreiecke in den oberen Knoten hängen.

== Zeitmessungen <sec:messung2>

Gemessen wird wie in Aufgabe 1, aber wie in der Aufgabenstellung verlangt bei 1024 × 768 Pixeln. Brute Force wurde dafür erneut gemessen.

==== Vergleich der Suchstrukturen.
#let namen = (("Brute Force", "brute"), ("Mitte", "middle"), ("Median", "median"), ("SAH", "sah"))
@tab:strukturen stellt die vier Suchen bei einem Sehstrahl je Pixel gegenüber.

#figure(
  caption: [Vergleich der Suchstrukturen (1024 × 768 Pixel, 1 Sehstrahl je Pixel, 3 Läufe)],
  text(size: 9pt)[
    #ztable(
      columns: 7,
      align: (left, right, right, right, right, right, right),
      format: (none, auto, auto, auto, auto, auto, auto),
      table.header([*Suche*], [*Bauen [ms]*], [*Rendern [s]*], [*Faktor*], [*Tests [Mio.]*], [*Tests je Strahl*], [*Slab-Tests [Mio.]*]),
      ..for (name, st) in namen {
        (
          [#name],
          if st == "brute" { [–] } else { fest(bauen2(st, "mt", 1024, 768, 1), 1) },
          fest(zeit2(st, "mt", 1024, 768, 1), 2),
          fest(faktor(st), 1),
          fest(tests2(st, 1024, 768, 1) / 1e6, 1),
          fest(je-strahl(st, 1024, 768, 1), 0),
          if st == "brute" { [–] } else { fest(zaehler2(st, "mt", 1024, 768, 1, "boxen") / 1e6, 1) },
        )
      },
    )
  ],
) <tab:strukturen>

Der Baum mit Median ist um den Faktor #z(faktor("median"), stellen: 1) schneller als Brute Force, der mit Mitte um #z(faktor("middle"), stellen: 1) und der mit SAH um #z(faktor("sah"), stellen: 1). Die Tests sinken beim Median von #z(je-strahl("brute", 1024, 768, 1), stellen: 0) auf #z(je-strahl("median", 1024, 768, 1), stellen: 0) je Strahl. Dafür kommen Slab-Tests und der rekursive Durchlauf hinzu. Ein Slab-Test dauert #z(float(kosten.box_ns), stellen: 1) ns, ein Dreieckstest #z(float(kosten.dreieck_ns), stellen: 1) ns. Beim Median entfallen damit rund #z(tests2("median", 1024, 768, 1) * float(kosten.dreieck_ns) / 1e9 / zeit2("median", "mt", 1024, 768, 1) * 100, stellen: 0) % der Zeit auf Dreieckstests und nur #z(zaehler2("median", "mt", 1024, 768, 1, "boxen") * float(kosten.box_ns) / 1e9 / zeit2("median", "mt", 1024, 768, 1) * 100, stellen: 0) % auf Slab-Tests. In einer früheren Fassung griff der Slab-Test über `Vector::operator[]` zu, der in `math.cc` instanziiert ist und bei jedem Zugriff als Funktion aufgerufen wird. Ein Test dauerte dadurch rund 15 ns. SAH baut den Baum in #z(bauen2("sah", "mt", 1024, 768, 1), stellen: 0) ms statt #z(bauen2("median", "mt", 1024, 768, 1), stellen: 1) ms. Es lässt sogar mehr Dreiecke in inneren Knoten hängen, #z(bz("sah", 16, "haengend") / dreiecke * 100, stellen: 0) % statt #z(bz("median", 16, "haengend") / dreiecke * 100, stellen: 0) % beim Median. Diese liegen aber weiter unten im Baum, wo nur wenige Strahlen ihre Listen erreichen. An der Wurzel hängen bei SAH #num(str(wurzel("sah"))) Dreiecke, beim Median #num(str(wurzel("median"))).

==== Sehstrahlen und Auflösung.
#let auf = ((320, 240), (640, 480), (1024, 768))
#let faktoren = auf.map(((w, h)) => zeit2("brute", "mt", w, h, 1) / zeit2("median", "mt", w, h, 1))
@tab:sehstrahlen zeigt die in der Aufgabenstellung verlangte Einstellung mit 16 Sehstrahlen je Pixel. Brute Force ist dafür aus einem Sehstrahl hochgerechnet, da die Laufzeit in Aufgabe 1 linear mit der Zahl der Sehstrahlen wuchs.

#figure(
  caption: [Zeiten bei 1024 × 768 Pixeln und 16 Sehstrahlen je Pixel (3 Läufe, Brute Force aus @tab:strukturen hochgerechnet)],
  text(size: 9pt)[
    #ztable(
      columns: 4,
      align: (left, right, right, right),
      format: (none, auto, auto, auto),
      table.header([*Suche*], [*Rendern [s]*], [*je Sehstrahl [µs]*], [*Faktor*]),
      [Brute Force (hochgerechnet)], fest(ref2 * 16, 1), fest(ref2 * 1e6 / (1024 * 768), 2), [1,0],
      ..for (name, st) in (("Median", "median"), ("SAH", "sah")) {
        let t = zeit2(st, "mt", 1024, 768, 16)
        ([#name], fest(t, 1), fest(t * 1e6 / (1024 * 768 * 16), 2), fest(ref2 * 16 / t, 1))
      },
    )
  ],
) <tab:sehstrahlen>

Statt hochgerechnet #z(ref2 * 16 / 60, stellen: 0) Minuten braucht das Bild mit SAH #z(zeit2("sah", "mt", 1024, 768, 16), stellen: 0) s. Die Hochrechnung ist eine Näherung, in Aufgabe 1 brauchten 16 Sehstrahlen je Pixel etwas weniger als das 16-Fache. Die Faktoren liegen daher bei rund 60 und rund 100. Bei 320 × 240, 640 × 480 und 1024 × 768 Pixeln liegt der Faktor des Medians gegenüber Brute Force zwischen #z(calc.min(..faktoren), stellen: 1) und #z(calc.max(..faktoren), stellen: 1), da beide Suchen proportional zur Zahl der Strahlen arbeiten.

==== Blattgröße und Dreieckszahl.
#let blatt-zeiten = (1, 2, 4, 8, 16, 32).map(b => zeit2("median", "mt", 1024, 768, 1, blatt: b))
Kleine Blätter sparen Schnitttests und machen den Baum tiefer, große sparen Knoten und Slab-Tests. Beim Median liegen die Zeiten für Blattgrößen von 1 bis 32 zwischen #z(calc.min(..blatt-zeiten), stellen: 2) und #z(calc.max(..blatt-zeiten), stellen: 2) s und damit innerhalb der Abweichung zwischen zwei Messreihen. Dieselbe Konfiguration mit Blattgröße 16 ergab #z(zeit2("median", "mt", 1024, 768, 1), stellen: 2) s in @tab:strukturen und #z(zeit2("median", "mt", 1024, 768, 1, blatt: 16), stellen: 2) s in dieser Reihe. Erst Blattgröße 64 ist mit #z(zeit2("median", "mt", 1024, 768, 1, blatt: 64), stellen: 2) s messbar langsamer. Für zufällige Teilmengen der Szene steigen die Tests je Primärstrahl bei 160 × 120 Pixeln beim Median von #z(skal("median", 2254), stellen: 0) bei #num("2254") auf #z(skal("median", 18032), stellen: 0) bei #num("18032") Dreiecken, bei SAH von #z(skal("sah", 2254), stellen: 0) auf #z(skal("sah", 18032), stellen: 0). Die Teilmengen behalten die Größe der Dreiecke und ändern nur ihre Dichte. Der Versuch zeigt daher, wie der Baum mit dünner besetzten Szenen umgeht, prüft aber kein logarithmisches Wachstum bei feiner aufgelösten Flächen.

==== Badouel mit k-d-Baum.
#let mt-baum = zeit2("median", "mt", 1024, 768, 1)
#let ba-baum = zeit2("median", "badouel", 1024, 768, 1)
Mit Median-Baum braucht Badouel #z(ba-baum, stellen: 2) s und Möller-Trumbore #z(mt-baum, stellen: 2) s. Der Faktor #z(ba-baum / mt-baum, stellen: 2) ist kleiner als die #z(zeit("badouel", 320, 240, 1) / zeit("mt", 320, 240, 1), stellen: 2) bei Brute Force, da Slab-Tests und Durchlauf einen Teil der Zeit ausmachen.

==== Folgerung.
Der k-d-Baum verkürzt die Rechenzeit bei 1024 × 768 Pixeln um den Faktor #z(faktor("median"), stellen: 0) mit Median und #z(faktor("sah"), stellen: 0) mit SAH. Den größten Teil der Zeit brauchen weiterhin die Dreieckstests. Sie rufen die Operatoren der Vektorklasse als Funktionen auf, da diese in `math.cc` instanziiert sind. Diese Tests soll Aufgabe 3 beschleunigen.
