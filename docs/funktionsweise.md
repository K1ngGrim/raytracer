# Funktionsweise des Raytracers und des k-d-Baums

Dieses Dokument erklärt, was der Raytracer tut, wie der Code aufgebaut ist und wie der k-d-Baum aus Aufgabe 2 funktioniert, von den Grundlagen bis zur Umsetzung. Dateiverweise beziehen sich auf das Wurzelverzeichnis des Repos.

---

## 1. Grundidee des Raytracings

Ein Bild besteht aus Pixeln. Für jedes Pixel fragt der Raytracer: *Welches Licht kommt aus dieser Richtung bei der Kamera an?* Dazu schickt er von der Kamera einen **Sehstrahl** (Primärstrahl) durch das Pixel in die Szene und sucht das **erste Objekt**, das dieser Strahl trifft. Im Trefferpunkt wird die Farbe berechnet:

- **Direktes Licht:** Ein **Schattenstrahl** vom Trefferpunkt zur Lichtquelle prüft, ob etwas dazwischen liegt. Ist der Weg frei, wird die Fläche beleuchtet, sonst liegt sie im Schatten.
- **Spiegelung und Brechung (Whitted 1980):** An spiegelnden Flächen wird ein **gespiegelter Strahl**, an durchsichtigen ein **gebrochener Strahl** weiterverfolgt. Für diese Folgestrahlen beginnt die gleiche Rechnung von vorn, also rekursiv, bis eine maximale Tiefe erreicht ist.

Ein Strahl ist eine Halbgerade `p(t) = o + t·d` mit Ursprung `o`, Richtung `d` und Parameter `t > 0`. „Das erste Objekt“ heißt: der Treffer mit dem kleinsten positiven `t`.

Fast die gesamte Rechenzeit steckt in der Frage *„Welches Dreieck trifft dieser Strahl zuerst?“*. In Aufgabe 1 wird sie per Brute Force beantwortet: jeder Strahl gegen alle 18 032 Dreiecke. Aufgabe 2 beschleunigt genau diese Suche mit dem k-d-Baum. Aufgabe 3 soll sie mit AVX parallelisieren.

---

## 2. Programmablauf (`raytracer.cc`)

1. **Kommandozeile lesen**

   ```
   raytracer [szene.obj] [-w breite] [-h hoehe] [-s sehstrahlen] [-d tiefe] [--badouel]
             [--accel brute|middle|median|sah] [--leaf n] [-o ausgabe.bmp]
   ```

   Voreinstellungen: 1280 × 720, 1 Sehstrahl je Pixel, Tiefe 5, Möller-Trumbore, Median-Baum mit Blattgröße 16.
2. **Szene aufbauen**
   - Ohne OBJ-Datei: `build_sphere_box` legt eine Cornell-Box aus fünf riesigen Kugeln als Wände an, dazu eine diffuse und eine spiegelnde Kugel.
   - Mit OBJ-Datei: `load_obj` liest Dreiecke und Materialien. Danach setzt `place_camera_and_light` Kamera und Licht anhand des Quaders um die Szene. Wavefront kennt weder Kamera noch Licht, also hängen beide nur von der Szene ab und sind für alle Messungen gleich.
   - `scene.ray_bias = 1e-4 · Diagonale` ist der Versatz für Folgestrahlen (siehe Abschnitt 6).
3. **Baum bauen** (wenn `--accel` nicht `brute` ist): `scene.build_kd_tree(strategy, leaf)` und Ausgabe von `TIME: build` und `TREE: …`.
4. **Rendern:** `Renderer::render()` liefert ein Bild als `std::vector<uint32_t>` mit je einem Pixel `0x00RRGGBB`. Die Zeit wird als `TIME: render` ausgegeben.
5. **Statistik:** `STATS: primary, secondary, shadow, tests, hits, boxes`. Das Messskript liest diese Zeilen aus.
6. **BMP schreiben:** `save_bmp` in `io/bmp.cc`.

---

## 3. Aufbau des Codes

| Verzeichnis | Inhalt |
|---|---|
| `math/` | `Vector<F, N>` (Laborvorlage), `color` (= `Vector3df`), `median_of_medians.h` |
| `geometry/` | `Ray`, `Sphere`, `Triangle` mit Schnitttests (Labor), `refract`, `BoundingBox` mit Slab-Test |
| `scene/` | `Material`, `PointLight`, `SceneObject`-Hierarchie, `Scene` mit den Suchen, `KDTree` |
| `render/` | `Camera`, `Shader`, `Renderer` |
| `io/` | Wavefront-Import (`obj_loader`), BMP-Ausgabe (`bmp`) |

Wer ruft wen auf:

```
main ──> Renderer.render() ──> Camera.primary_ray(x, y)
                           └─> Shader.trace(ray, depth) ──> Scene.nearest_hit / Scene.any_hit
                                                               ├─ Brute Force: alle SceneObject.intersects
                                                               └─ KDTree.nearest / KDTree.any ──> SceneObject.intersects
```

Der Shader weiß nicht, ob Brute Force oder Baum sucht. Die Szene wiederum weiß nicht, welches Schnittverfahren ein Dreieck benutzt. Beides ist über Schnittstellen entkoppelt.

### 3.1 Objekte und Polymorphie (`scene/scene_object.h`)

```
SceneObject (abstrakt)          material
 ├─ SphereObject                 sphere
 └─ TriangleObject (abstrakt)    triangle (3 Eckpunkte + 3 Eckpunktnormalen)
     ├─ MoellerTrumboreTriangle  überschreibt intersects
     └─ BadouelTriangle          überschreibt intersects, speichert Ebene + Projektionsachsen
```

Virtuelle Methoden:

| Methode | Aufgabe |
|---|---|
| `intersects(ray, context)` | Schnitttest. Setzt `t`, Schnittpunkt, `u`, `v` und die geometrische Normale. |
| `shading_normal(ray, context)` | Normale für die Beleuchtung, normiert und dem Strahl entgegen gerichtet |
| `ray_starts_inside(ray)` | Läuft der Strahl im Inneren des Objekts? Wichtig für die Brechung. |
| `bounds()` | kleinste achsenparallele Box um das Objekt, für den k-d-Baum |

Welches Dreiecksverfahren gilt, entscheidet **einmal** die Fabrikfunktion `make_triangle(method, …)` beim Einlesen. Danach gibt es in den Suchen kein `if` mehr, sondern nur den virtuellen Aufruf. So hat es der Prof verlangt.

---

## 4. Kamera und Renderer

### 4.1 Kamera (`render/camera.cc`)

Lochkamera mit einer Bildebene im Abstand `focal_length = 5`:

1. `place(position, target, fov)` berechnet:
   - die Höhe der Bildebene `2 · 5 · tan(fov/2)` und die Breite über das Seitenverhältnis,
   - ein Orthonormalsystem: `w` zeigt von der Kamera weg (`position − target`), `u = up × w` nach rechts, `v = w × u` nach oben,
   - `pixel_delta_u` und `pixel_delta_v`, also den Abstand zwischen zwei Pixelmitten nach rechts bzw. unten, sowie `pixel00` als Mitte des Pixels oben links.
2. `primary_ray(x, y)` liefert den Strahl von der Kamera zum Punkt `pixel00 + x·Δu + y·Δv`. Die Richtung ist **nicht normiert**.

### 4.2 Renderer (`render/renderer.cc`)

Doppelte Schleife über die Zeilen `y` und Spalten `x`:

- Bei einem Sehstrahl je Pixel geht der Strahl durch die Pixelmitte.
- Bei mehreren Sehstrahlen liegen sie zufällig im Pixel (`random_float() − 0.5`), und ihre Farben werden gemittelt. Das ist Kantenglättung (Antialiasing).
- `render_pixel` begrenzt jede Farbkomponente auf [0, 1] und wandelt sie in 8 Bit um.

`rand()` läuft ohne eigenen Startwert. Jeder Lauf ist dadurch deterministisch und liefert dasselbe Bild und dieselben Zähler. Das ist wichtig für den Bildvergleich und die Messungen.

---

## 5. Schnitttests

### 5.1 Kugel (`geometry/geometry.tcc`, Labor)

Den Strahl in die Kugelgleichung `|p − c|² = r²` eingesetzt, ergibt sich eine quadratische Gleichung in `t`. Ohne Lösung gibt es keinen Treffer. Sonst gilt die kleinere positive Lösung, liegt der Ursprung in der Kugel, die größere. Die Normale ist `(p − c)/r`. Liegt der Ursprung in der Kugel, wird sie umgedreht.

### 5.2 Möller-Trumbore (`Triangle::intersects_moeller_trumbore`)

Ein Punkt im Dreieck lässt sich schreiben als `a + β(b − a) + γ(c − a)` mit β ≥ 0, γ ≥ 0, β + γ ≤ 1 (**baryzentrische Koordinaten**). Gleichgesetzt mit `o + t·d` ergibt das ein lineares 3×3-System in (t, β, γ). Möller-Trumbore löst es mit der **Cramerschen Regel** und Kreuzprodukten:

```
e1 = b − a,  e2 = c − a
p  = d × e2,  det = e1 · p          (det ≈ 0 → Strahl parallel)
s  = o − a,   β = (s · p) / det      (β ∉ [0,1] → raus, erster früher Abbruch)
q  = s × e1,  γ = (d · q) / det      (γ < 0 oder β+γ > 1 → raus, zweiter früher Abbruch)
t  = (e2 · q) / det                  (t < 0 → raus)
```

Bis zum ersten Abbruch fallen 13 Multiplikationen und **eine** Division an. Ebene und Schnittpunkt werden gar nicht berechnet.

### 5.3 Badouel (`BadouelTriangle::intersects`)

Badouel (Graphics Gems, 1990) arbeitet in zwei Stufen:

1. **Vorberechnung** im Konstruktor, einmal je Dreieck:
   - Normale `N = (b − a) × (c − a)` und Ebenenkonstante `d = −N·a`,
   - Projektionsachsen: Die Achse mit der größten Normalenkomponente fällt weg (`axis_u`, `axis_v` sind die beiden anderen). In dieser Projektion erscheint das Dreieck am größten, die Rechnung ist also numerisch am stabilsten.
   - Reihenfolge der beiden Achsen: `axis_u` ist die, auf der die Kante `b − a` die größere Komponente hat. Sonst teilt die Formel für `α` bei fast senkrechten Kanten durch eine Zahl nahe 0 und wird ungenau. Der Sonderzweig für `u1 == 0` aus dem Paper greift damit nur noch bei entarteten Dreiecken.
2. **Test:**
   - Schnitt mit der Ebene: `t = −(d + N·o)/(N·d_ray)`, danach der Punkt `P`.
   - `P`, `b` und `c` relativ zu `a` auf die beiden Achsen projizieren, das ergibt `u0, v0, u1, v1, u2, v2`.
   - Das 2×2-System `P − a = α(b − a) + β(c − a)` lösen. Ist `u1 == 0`, gilt ein eigener Zweig mit `β = u0/u2`, sonst die allgemeine Formel. Nach `β` kann der Test abbrechen.
   - Ein Treffer liegt vor bei `α ≥ 0`, `β ∈ [0,1]` und `α + β ≤ 1`.

Bis zum ersten Abbruch braucht Badouel ebenfalls 13 Multiplikationen, aber **zwei** Divisionen, und die zweite wartet auf die erste. Gemessen ist das etwa 2-mal so langsam wie Möller-Trumbore.

Beide Verfahren liefern dieselbe Konvention: `u` = Gewicht von `a`, `v` = Gewicht von `b`.

### 5.4 Normale für die Beleuchtung (`TriangleObject::shading_normal`)

Die Eckpunktnormalen werden mit den baryzentrischen Koordinaten gemischt: `u·na + v·nb + (1−u−v)·nc`. Dadurch wirkt die Teekanne glatt statt facettiert. Danach wird die Normale normiert, an der Dreiecksorientierung ausgerichtet und gegen den Strahl gedreht. Die Beleuchtung sieht also immer die Seite, von der der Strahl kommt.

`ray_starts_inside` vergleicht für Dreiecke die Richtung mit der Außennormale `(b − a) × (c − a)`: Zeigen beide in dieselbe Richtung, verlässt der Strahl den Körper. Das setzt voraus, dass geschlossene Körper konsistent orientiert sind.

---

## 6. Beleuchtung nach Whitted (`render/shader.cc`)

`Shader::trace(ray, depth)`:

1. Bei `depth ≤ 0` ist das Ergebnis schwarz und die Rekursion endet.
2. `scene.nearest_hit` liefert den nächsten Treffer. Ohne Treffer gibt es die Himmelsfarbe (Verlauf von Weiß nach Hellblau).
3. **Direktes Licht** `direct_light`:
   ```
   L = Ka + Σ über sichtbare Lichter ( Kd · cos θ  +  Ks · (cos α)^Ns ) · Lichtfarbe
   ```
   - `cos θ = N · L` (Lambert). Bei `cos θ ≤ 0` zeigt die Fläche vom Licht weg, dann gibt es keinen Schattenstrahl.
   - **Schattenstrahl** mit Ursprung `P + bias·N` und Richtung `Licht − P`, unnormiert. Das Licht liegt damit genau bei `t = 1`, und `any_hit(ray, 1)` meldet jeden Treffer mit `0 < t < 1` als Schatten.
   - **Phong-Glanzlicht:** Die Lichtrichtung wird an der Normale gespiegelt (`R = 2·cosθ·N − L`) und mit der Richtung zum Auge verglichen (`cos α = R · V`).
4. **Deckkraft `d`:** Die eigene Farbe der Fläche zählt nur mit `d = 1 − transparency`. Das entspricht der MTL-Spezifikation, nach der `d` die Fläche mit dem Dahinterliegenden überblendet. Ohne diese Gewichtung wird Glas milchig weiß.
5. **Brechung** (nur bei `transparency > 0`):
   - Das Verhältnis der Brechungsindizes ist `1/Ni` beim Eintritt und `Ni` beim Austritt. Was davon gilt, entscheidet `ray_starts_inside`.
   - `refract` berechnet die Richtung nach Snellius. Ist keine Brechung möglich (**Totalreflexion**), geht das Gewicht der Brechung an die Spiegelung.
   - Der gebrochene Strahl startet bei `P − bias·N`, also auf der anderen Seite der Fläche, und zählt mit `transparency`.
6. **Spiegelung** (bei `Ks > 0`): `R = D − 2(D·N)N`. Der Strahl startet bei `P + bias·N` und zählt mit `Ks`.

**Warum `bias`?** Wegen der Rundung liegt der berechnete Schnittpunkt oft minimal unter der Fläche. Ein Folgestrahl ohne Versatz würde dieselbe Fläche sofort wieder treffen. Das sind die bekannten Pickel und Streifen, auch „Shadow Acne“ genannt.

**Materialien aus der MTL-Datei** (`io/obj_loader.cc`):

| MTL-Wert | Feld im Code |
|---|---|
| `Ka` | `ambient` |
| `Kd` | `diffuse` |
| `Ks` | `specular` |
| `Ns` | `shininess` |
| `Ni` | `refraction_index` |
| `d` | `transparency = 1 − d` |
| `Tr` | `transparency = Tr` |

`illum` wird nicht ausgewertet. Ob eine Fläche spiegelt, ergibt sich allein aus `Ks`. In der Testszene spiegeln Porzellan (`Ks 0.4`) und Glas (`Ks 0.3`, `d 0.3`). Ton und die Aluminiumplatte haben `Ks 0` und bleiben matt.

---

## 7. Die Suche in der Szene (`scene/scene.cc`)

Zwei Fragen stellt der Shader:

| Methode | Frage | Brute Force |
|---|---|---|
| `nearest_hit(ray, ctx)` | Welches Objekt trifft der Strahl zuerst? | Alle Objekte testen und das kleinste `t > 0` merken. Erst für den Sieger wird `shading_normal` berechnet. |
| `any_hit(ray, max_t)` | Trifft irgendetwas mit `0 < t < max_t`? | Abbruch beim ersten Treffer, deshalb ist der Schattentest billiger. |

Ist ein Baum gebaut (`build_kd_tree`), leiten beide Methoden an `KDTree::nearest` bzw. `KDTree::any` weiter. Die Zähler sind:

- `intersection_tests`: Tests Strahl gegen Objekt
- `intersections_found`: davon echte Schnittpunkte
- `box_tests`: Slab-Tests im Baum
- `nearest_queries` und `any_queries`: Zahl der Suchen. Daraus ergeben sich Primär-, Folge- und Schattenstrahlen.

`Scene::add` verwirft einen vorhandenen Baum, weil er neue Objekte nicht kennt.

---

## 8. k-d-Baum: Grundlagen

### 8.1 Warum überhaupt?

Brute Force kostet je Strahl `O(n)` Tests bei `n` Dreiecken. Bei 1024 × 768 Pixeln mit rund 1,4 Mio. Strahlen und 18 032 Dreiecken sind das 23,7 Milliarden Tests und rund 197 s. Die meisten Dreiecke liegen aber weit weg vom Strahl. Ein Strahl, der links durch die Szene läuft, muss die Dreiecke rechts gar nicht ansehen.

**Raumunterteilung** nutzt das aus. Man zerlegt den Raum in Zellen, merkt sich, welche Objekte in welcher Zelle liegen, und testet nur die Objekte der Zellen, die der Strahl durchläuft.

### 8.2 Was ist ein k-d-Baum?

Ein **k-dimensionaler Baum** (Bentley 1975) ist ein **binärer Baum** über einem k-dimensionalen Raum, hier k = 3.

- **Jeder Knoten** steht für einen Teil des Raums. Die Wurzel deckt die ganze Szene ab.
- **Ein innerer Knoten** teilt seinen Raumteil mit einer **achsenparallelen Ebene**, etwa `x = 2.5`, in zwei Hälften: links (`x < 2.5`) und rechts (`x > 2.5`). Jede Hälfte ist ein Teilbaum. Die Achse kann je Knoten wechseln.
- **Ein Blatt** wird nicht weiter geteilt und speichert die Liste seiner Objekte.

Achsenparallele Ebenen sind billig. Ob ein Objekt links oder rechts liegt, ist ein einziger Zahlenvergleich auf einer Koordinate. Achsenparallele Boxen lassen sich mit dem Slab-Test sehr schnell gegen einen Strahl testen.

Beispiel in 2D:

```
            Wurzel: x = 5
           /              \
     y = 3                 y = 7
    /     \               /     \
 Blatt   Blatt         Blatt   Blatt
 {A,B}   {C}           {D,E}   {F}
```

### 8.3 Bounding Boxes und der Slab-Test

Eine **AABB** (axis-aligned bounding box) ist durch die kleinste Ecke `min` und die größte Ecke `max` gegeben. Sie ist der Schnitt von drei **Slabs**, also Schichten zwischen zwei parallelen Ebenen: `min.x ≤ x ≤ max.x` usw.

**Slab-Test** (Kay & Kajiya 1986): Für jede Achse berechnet man, bei welchem `t` der Strahl die beiden Ebenen dieses Slabs schneidet:

```
t_near = (min.x − o.x) / d.x
t_far  = (max.x − o.x) / d.x        (bei d.x < 0 vertauschen)
```

Der Strahl ist für `t ∈ [t_near, t_far]` innerhalb des x-Slabs. In der Box ist er dort, wo er in **allen drei** Slabs gleichzeitig ist, also im Schnitt der drei Intervalle:

```
t0 = max(t_near_x, t_near_y, t_near_z, 0)
t1 = min(t_far_x,  t_far_y,  t_far_z,  max_t)
Treffer  ⇔  t0 ≤ t1
```

`max_t` ist der Abstand des bisher besten Treffers. Eine Box, die erst **dahinter** beginnt, ist uninteressant. Dieser Vergleich ist der Kern des Beschneidens (Pruning).

### 8.4 Objekte, die die Trennebene schneiden

Ein Dreieck kann über die Trennebene hinausragen. Dafür gibt es drei übliche Lösungen:

1. **Referenz in beide Teilbäume** (klassisch, z. B. in PBRT): Das Objekt steht in beiden Hälften. Die Suche bleibt nah an `O(log n)`, dafür wird Speicher dupliziert, und ein Objekt kann mehrfach getestet werden.
2. **Objekt am inneren Knoten behalten:** So macht es das Aufgabenblatt und so ist es hier umgesetzt. Jedes Objekt steht in genau einer Liste, ohne Duplikate. Dafür muss jeder Strahl, der den Knoten besucht, auch dessen Liste prüfen.
3. **Objekt zerschneiden** (Clipping): aufwendig und hier nicht verwendet.

### 8.5 Wo liegt die Trennebene?

| Strategie | Idee | Vorteil | Nachteil |
|---|---|---|---|
| **Räumliche Mitte** (`middle`) | Mitte der längsten Achse des Raumbereichs | sehr einfach | Bei ungleich verteilten Objekten bleiben viele Teilungen leer, der Baum wird tief. |
| **Objekt-Median** (`median`) | Median der Objektmittelpunkte | ausgeglichener Baum mit Tiefe ≈ log₂ n | ignoriert, wo leerer Raum ist |
| **SAH** (`sah`) | Ebene mit den geringsten erwarteten Kosten | in der Praxis die schnellste Suche | teurerer Aufbau |

**Surface Area Heuristic (MacDonald & Booth 1990):** Trifft ein zufälliger Strahl eine konvexe Box `A`, trifft er eine darin liegende Box `B` mit der Wahrscheinlichkeit `Oberfläche(B) / Oberfläche(A)`. Die erwarteten Kosten einer Teilung sind damit

```
K = K_Durchlauf + K_Test · ( N_Knoten + N_L · A_L/A + N_R · A_R/A )
```

Dabei ist `N_Knoten` die Zahl der Objekte, die am Knoten bleiben, weil sie die Ebene schneiden. Sie werden immer getestet. Ein Blatt kostet `K_Test · N`. Man probiert mehrere Ebenen aus und nimmt die billigste. Ist keine billiger als ein Blatt, wird nicht geteilt.

### 8.6 Suche im Baum (Traversierung)

Die Suche nach dem nächsten Treffer läuft rekursiv, **von vorne nach hinten**:

1. Trifft der Strahl die Box des Knotens nicht, oder erst hinter dem bisher besten Treffer, endet die Suche in diesem Teilbaum.
2. Zuerst kommt der Teilbaum, den der Strahl **zuerst durchläuft**, danach der andere.
3. Findet sich vorne ein Treffer bei `t*`, dann ist der hintere Teilbaum oft komplett **hinter** `t*` und fällt in Schritt 1 sofort weg.

Ein gut gebauter Baum braucht bei `n` Objekten typischerweise etwa `O(log n)` Schritte und wenige Tests je Strahl, statt `n` Tests.

Der **Schattentest** braucht nicht den nächsten, sondern **irgendeinen** Treffer vor dem Licht. Er bricht beim ersten Treffer ab.

### 8.7 Aufwand des Aufbaus

| Strategie | Aufwand je Ebene des Baums | Gesamt |
|---|---|---|
| Median (mit Median of Medians) | linear | `O(n log n)` bei Tiefe `log n` |
| SAH | 3 Achsen × 15 Kandidaten × alle Objekte des Knotens | ebenfalls etwa `O(n log n)`, aber mit großer Konstante (136 ms statt 7 ms) |

---

## 9. Der k-d-Baum im Code (`scene/kd_tree.h`, `scene/kd_tree.cc`)

### 9.1 Datenstrukturen

```cpp
struct Item {               // nur beim Aufbau
    const SceneObject *object;
    BoundingBox box;        // einmal berechnet, danach wiederverwendet
};

struct Node {
    BoundingBox box;        // um ALLE Objekte dieses Knotens und seiner Teilbäume
    BoundingBox list_box;   // nur um die Objekte der eigenen Liste
    int   axis;             // Achse der Trennebene (0 = x, 1 = y, 2 = z)
    float split;            // Lage der Ebene
    std::unique_ptr<Node> left, right;
    std::vector<const SceneObject *> objects;   // innerer Knoten: Objekte auf der Ebene, Blatt: alle
};
```

Der Baum speichert nur **Zeiger**. Die Objekte gehören der Szene.

Wichtig: Jeder Knoten hat eine **enge Box um seine Objekte**, nicht nur den geometrischen Halbraum. Die beiden Boxen der Kinder können sich deshalb überlappen, weil ein Objekt, das an der Ebene hängt, in beide hineinragt. Nicht überlappen können nur die Objekte selbst, links und rechts liegen strikt auf ihrer Seite.

### 9.2 Aufbau: `KDTree::build(items, region, depth)`

1. Box des Knotens aus allen `items` bilden.
2. `choose_split` fragen, ob und wo geteilt wird:
   - `middle`: längste Achse von `region` halbieren. `region` ist der geerbte Raumbereich, bei der Wurzel die Szenenbox. Er wird an jeder Ebene halbiert, auch wenn eine Seite leer ist.
   - `median`: längste Achse der **Knotenbox**. Die Ebene liegt am Median der Mittelpunkte, bestimmt mit `nth_element_median_of_medians`.
   - `sah`: `choose_sah_split` prüft je Achse 15 Ebenen zwischen kleinstem und größtem Mittelpunkt und berechnet für jede die Kosten nach 8.5. Dabei ist `K_Durchlauf = 0.5` und `K_Test = 1`, denn ein Slab-Test (3,6 ns) kostet etwa halb so viel wie ein Dreiecktest (7,7 ns). Nur Knoten mit mehr als 2 Objekten werden geprüft. `--leaf` spielt bei SAH keine Rolle.
3. Verteilen:
   ```cpp
   if (item.box.max[axis] < split)      left.push_back(item);    // ganz links
   else if (item.box.min[axis] > split) right.push_back(item);   // ganz rechts
   else { node->objects.push_back(...); node->list_box.merge(item.box); }   // auf der Ebene
   ```
4. Sind `left` und `right` beide leer, wird der Knoten ein **Blatt** mit allen Objekten. Das passiert, wenn die Teilung nicht gewünscht ist oder nichts abspaltet. Sonst geht es rekursiv weiter mit `left_region` bzw. `right_region` und Tiefe + 1.
5. Der Aufbau endet spätestens bei **Tiefe 32**.

**Warum der Median immer Fortschritt bringt:** Das Objekt, dessen Mittelpunkt genau der Median ist, berührt die Ebene und bleibt am Knoten. Alles, was ganz links oder ganz rechts liegt, wandert nach unten. Solange überhaupt etwas abgespalten wird, schrumpfen die Listen. Sonst entsteht ein Blatt, eine Endlosrekursion ist also ausgeschlossen.

**Regel aus dem Aufgabenblatt:** Ein Dreieck gehört an den Knoten, wenn Eckpunkte auf beiden Seiten liegen. Der Code prüft stattdessen die Box des Dreiecks gegen die Ebene. Das ist gleichwertig: Liegen alle drei Eckpunkte auf einer Seite, liegt auch ihre Box dort, und umgekehrt.

### 9.3 Suche: `KDTree::nearest_in(node, ray, inverse, nearest_t, …)`

```cpp
++box_tests;
if (!node.box.intersects(origin, inverse, nearest_t, t_enter)) return;   // (1) Box verfehlt / zu weit

first = left, second = right;
if (ray.direction[node.axis] < 0) swap(first, second);                  // (2) vorderer Teilbaum zuerst
if (first)  nearest_in(*first,  ...);                                    //     senkt evtl. nearest_t
if (second) nearest_in(*second, ...);                                    //     scheitert dann oft an (1)

if (innerer Knoten && Liste nicht leer) {                                // (3) eigene Liste
    ++box_tests;
    if (!node.list_box.intersects(origin, inverse, nearest_t, t_enter)) return;
}
for (object : node.objects) { ++object_tests; if (object->intersects(...) && 0 < t < nearest_t) merken; }
```

- **(1) Pruning:** `nearest_t` startet bei `FLT_MAX` und wird mit jedem besseren Treffer kleiner. Der Slab-Test mit `max_t = nearest_t` schneidet alles weg, was nur noch dahinter liegt.
- **(2) Reihenfolge:** Zeigt die Richtung auf der Teilungsachse ins Positive, durchläuft der Strahl zuerst die kleineren Koordinaten, also links, sonst rechts. Das ist die klassische Reihenfolge von vorne nach hinten. Sie ist nur eine **Optimierung**: Weil beide Kinder besucht werden, ist das Ergebnis auch bei anderer Reihenfolge korrekt.
- **(3) Liste zuletzt und mit eigener Box:** Die Objekte am inneren Knoten sind oft groß, etwa die langen Dreiecke der Bodenplatte. Die Knotenbox umfasst aber den ganzen Teilbaum, fast jeder Strahl würde die Liste also testen. Die enge `list_box` und das bis dahin kleinere `nearest_t` sparen diese Tests in den meisten Fällen. Das Gerüst der Vorlesung nennt diese Boxen `aabb_nodes`. Gemessen sanken die Tests je Primärstrahl damit beim Median von 700 auf 132.
- `inverse = 1/direction` wird **einmal pro Strahl** berechnet. Jeder Slab-Test braucht dann nur Multiplikationen.

`any_in` ist identisch aufgebaut, gibt aber beim ersten Treffer mit `0 < t < max_t` sofort `true` zurück, auch quer durch die Rekursion.

### 9.4 Slab-Test im Detail (`geometry/bounding_box.cc`)

```cpp
float t0 = 0, t1 = max_t;
for (axis in 0..2) {
    float near = (min[axis] - origin[axis]) * inverse[axis];
    float far  = (max[axis] - origin[axis]) * inverse[axis];
    if (near > far) swap(near, far);
    far *= ROUNDING;                     // 1 + 2·γ(3): Rundungsfehler-Schranke nach PBRT
    t0 = max(t0, near);  t1 = min(t1, far);
    if (t0 > t1) return false;
}
```

- **Richtung 0 auf einer Achse:** Der Kehrwert ist `+∞`. Dafür sorgt `inverse_direction`, das vorher `-0` zu `+0` macht (`d + 0.f`). Mit `-0` wäre der Kehrwert `-∞`, und ein Strahl genau auf einer Boxseite würde fälschlich verworfen. Liegt der Ursprung zwischen den Seiten, wird `near = −∞` und `far = +∞`, die Achse schränkt also nichts ein. Sonst werden beide `+∞` oder beide `−∞`, und das Intervall ist leer.
- **Ursprung genau auf einer Seite und Richtung 0:** `0 · ∞ = NaN`. `std::max(t0, NaN)` gibt `t0` zurück, weil jeder Vergleich mit NaN falsch ist. Die Achse wird dann ignoriert, der Strahl gilt als innen.
- **`ROUNDING`:** Ohne die Vergrößerung von `far` könnte ein Strahl, der eine Box genau an einer Seite streift, durch Rundung verloren gehen, und damit ein echter Treffer.
- In dieser Funktion wird direkt auf `.vector[i]` zugegriffen. `Vector::operator[]` ist in `math.cc` instanziiert und wäre jedes Mal ein echter Funktionsaufruf. Das hat den Slab-Test anfangs auf rund 15 ns gebremst, aktuell sind es 3,6 ns.

### 9.5 Median of Medians (`math/median_of_medians.h`)

Gesucht ist das Element, das nach dem Sortieren an Position `n/2` stünde, ohne vollständig zu sortieren. Das Verfahren stammt von Blum, Floyd, Pratt, Rivest und Tarjan (1973):

1. Elemente in **Fünfergruppen** teilen und jede Gruppe sortieren. Das sind höchstens 5 Elemente, also konstanter Aufwand.
2. Die Gruppenmediane an den Anfang tauschen und **rekursiv deren Median** bestimmen. Er wird das **Pivotelement**.
3. Garantie: Mindestens etwa 3/10 aller Elemente sind ≤ Pivot und 3/10 ≥ Pivot. Jede Runde verwirft also einen festen Anteil, deshalb ist die Laufzeit auch im **schlechtesten Fall linear**.
4. Mit einer **Dreiteilung** in `< Pivot | = Pivot | > Pivot` wird weitergesucht, und zwar nur im Bereich, der die gesuchte Position enthält.

Die Dreiteilung ist nötig, weil viele Dreiecke der Bodenplatte exakt denselben Mittelpunkt auf einer Achse haben. Mit nur zwei Bereichen würde die Folge bei vielen gleichen Werten nicht kleiner.

Gemessen ist das Verfahren etwa 1,5-mal so langsam wie `std::nth_element` (Introselect), aber etwa 2-mal so schnell wie Sortieren. Für den Aufbau spielt das keine Rolle, wenige Millisekunden insgesamt.

### 9.6 Was die Messungen zeigen (1024 × 768, 1 Sehstrahl je Pixel)

| Suche | Bauen | Rendern | Faktor | Tests je Strahl |
|---|---|---|---|---|
| Brute Force | — | 197 s | 1 | 17 131 |
| Mitte | 7 ms | 3,5 s | 55,8 | 257 |
| Median | 7 ms | 3,3 s | 59,1 | 241 |
| SAH | 136 ms | 2,0 s | 99,7 | 130 |

- Mit 16 Sehstrahlen je Pixel braucht SAH 31 s statt hochgerechnet 53 min.
- Die Tests je Strahl wachsen auch mit Baum **ungefähr linear** mit der Dreieckszahl, nicht logarithmisch. Ursache ist Variante 2 aus 8.4: Die Objekte, die eine Ebene schneiden, hängen in den inneren Knoten, beim Median an der Wurzel allein 456 Dreiecke (bei SAH 128). Ihre Zahl wächst bei Flächen aus Dreiecken etwa mit `n^(2/3)`, bei den großen Plattendreiecken noch stärker. Variante 1 mit Duplikaten würde das vermeiden.
- Mit Baum ist Badouel nur noch etwa 1,7-mal statt 2-mal so langsam wie Möller-Trumbore, weil Slab-Tests und Durchlauf einen Teil der Zeit ausmachen.

---

## 10. Tests

Mit `cd build && ctest` laufen alle Tests, aktuell 177.

Alle Tests nutzen GoogleTest. Jede Testdatei ist ein eigenes Programm in `build/`.

| Programm | prüft |
|---|---|
| `math_test` | Vektorrechnung |
| `median_of_medians_test` | Auswahl gegen Sortieren, auch mit vielen gleichen Werten |
| `geometry_test` | Kugel, Dreieck, Möller-Trumbore gegen den Kreuzprodukt-Test des Labors, Brechung |
| `bounding_box_test` | Slab-Test mit und ohne Kehrwert, Richtungen mit Nullen, Strahlen auf den Seiten |
| `scene_test` | Brute-Force-Suchen, Abbruch des Schattentests, Badouel in allen Projektionen und im Sonderzweig, Badouel gegen Möller-Trumbore |
| `kd_tree_test` | Baum gegen Brute Force für alle Strategien und Blattgrößen 1, 4, 16 mit Zufallsszenen, Sonderfälle (identische Dreiecke, flache Szenen, Dreieck über der Ebene), jedes Objekt genau einmal, Überspringen der Liste |
| `render_test` | Kamera, direktes Licht, Schatten, Glanzlicht, Spiegelung mit `Ks`, Deckkraft, Glas, Rekursionsende |
| `obj_loader_test` | Flächenformate, negative Indizes, Polygone, Materialwerte, Wahl des Schnittverfahrens |
| `bmp_test` | Dateigröße, Zeilenauffüllung, 4-GiB-Grenze |

Alle zusammen:

```bash
cd build && ctest
```
