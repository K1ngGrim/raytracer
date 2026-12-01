#ifndef KD_TREE_H
#define KD_TREE_H

#include "../geometry/bounding_box.h"
#include "scene_object.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// k-d-Baum zur Raumunterteilung der Szene. Er verkleinert die Zahl der Schnitttests je Strahl von der
// Zahl aller Objekte auf die der Objekte in den Boxen, die der Strahl durchlaeuft.
//
// Aufbau: Der Baum wird fuer alle Objekte auf einmal erstellt. Jeder Knoten hat eine Box, die genau alle
// Objekte in ihm und in seinen Teilbaeumen umschliesst. Ein Knoten mit mehr Objekten als ein Blatt aufnimmt
// teilt sie mit einer Ebene senkrecht zu einer Achse. Objekte, die ganz auf einer Seite
// liegen, gehen an den linken oder rechten Teilbaum. Ein Objekt, das die Ebene beruehrt oder durchstoesst,
// haengt am Knoten selbst, es steht also in genau einer Liste. Das ist dasselbe wie die Regel im Aufgabenblatt,
// ein Dreieck gehoere zu beiden Seiten, wenn Eckpunkte in beiden liegen: ein Dreieck, dessen Eckpunkte alle
// auf einer Seite liegen, liegt wegen der Konvexitaet der Box ganz dort. Der Aufbau bricht ab, wenn ein Knoten
// nicht mehr als max_leaf_size Objekte hat, die Teilung kein Objekt abspaltet oder die Tiefe 32 erreicht ist.
//
// Suche: Ein Knoten wird uebersprungen, wenn der Strahl seine Box nicht schneidet (Slab-Test) oder erst
// hinter dem bisher naechsten Treffer erreicht. Sonst werden zuerst die beiden Teilbaeume durchsucht, der
// den der Strahl zuerst durchlaeuft zuerst, und danach die Objekte des Knotens. Diese Liste hat bei einem
// inneren Knoten eine eigene Box, die nur die Objekte der Liste umschliesst (aabb_nodes im Geruest der
// Vorlesung). Sie ist viel kleiner als die Box des Knotens, weil die Objekte der Liste wenige, aber oft grosse
// Dreiecke sind, und spart ihre Tests fuer die meisten Strahlen.
class KDTree {
public:
    // Wo die Trennebene liegt
    enum class Strategy {
        Middle,   // in der Mitte der laengsten Achse des Raumbereichs des Knotens, wie im Aufgabenblatt
        Median,   // am Median der Mittelpunkte der Objekte, die Haelften sind gleich gross
        SAH       // dort, wo die geschaetzten Kosten nach der Surface Area Heuristic am kleinsten sind
    };

    // Zaehler der Suchen, jede Suche addiert ihre Werte
    struct Counters {
        uint64_t object_tests = 0;   // Schnitttests zwischen Strahl und Objekt
        uint64_t hits = 0;           // davon gefundene Schnittpunkte mit dem Objekt
        uint64_t box_tests = 0;      // Slab-Tests: einer je besuchtem Knoten und einer je Liste eines inneren Knotens
    };

    // Kennzahlen des gebauten Baums
    struct Info {
        size_t objects = 0;     // Objekte, fuer die der Baum gebaut wurde
        size_t stored = 0;      // Objekte in den Listen aller Knoten zusammen, jedes Objekt steht in genau einer, also gleich objects
        size_t nodes = 0;       // Knoten
        size_t leaves = 0;      // Knoten ohne Teilbaeume
        size_t depth = 0;       // Ebenen von der Wurzel bis zum tiefsten Blatt, die Wurzel allein ist 1
        size_t spanning = 0;    // Objekte, die in einem inneren Knoten haengen, weil sie die Ebene beruehren
        size_t largest_leaf = 0;
    };

    // baut den Baum fuer die Objekte. Die Objekte gehoeren dem Aufrufer und muessen den Baum ueberleben.
    // max_leaf_size ist die groesste Zahl von Objekten, die ein Knoten behaelt, ohne sie zu teilen. Bei SAH
    // entscheiden stattdessen die Kosten, nur Knoten mit hoechstens zwei Objekten werden nicht geteilt.
    KDTree(const std::vector<const SceneObject *> &objects, Strategy strategy = Strategy::Median, size_t max_leaf_size = 16);

    // naechster Treffer mit t > 0, wie Scene::nearest_hit. result enthaelt die geometrische Normale und
    // die Werte des Schnitttests des Treffers. nullptr, wenn der Strahl nichts trifft.
    const SceneObject *nearest(const Ray3df &ray, Intersection_Context<float, 3> &result, Counters &counters) const;

    // true, sobald irgendein Objekt den Strahl mit 0 < t < max_t schneidet, wie Scene::any_hit
    bool any(const Ray3df &ray, float max_t, Counters &counters) const;

    const Info &info() const { return this->build_info; }

    // Knoten und Objekte in den Listen der Knoten je Ebene, die Wurzel ist Ebene 0 (fuer die Auswertung)
    struct Level {
        size_t nodes = 0;
        size_t objects = 0;
    };
    std::vector<Level> levels() const;

    // Box und Ebene aller Knoten bis zur Ebene max_level (fuer die Auswertung)
    struct NodeBox {
        size_t level;
        BoundingBox box;
    };
    std::vector<NodeBox> node_boxes(size_t max_level) const;

    // Box um alle Objekte, leer bei einem Baum ohne Objekte
    BoundingBox bounds() const;

private:
    // Objekt mit seiner Box, damit sie beim Aufbau nur einmal berechnet wird
    struct Item {
        const SceneObject *object;
        BoundingBox box;
    };

    struct Node {
        BoundingBox box;                              // um alle Objekte des Knotens und seiner Teilbaeume
        BoundingBox list_box;                         // nur um die Objekte der Liste dieses Knotens, bei einem Blatt gleich box
        int axis = 0;                                 // Achse der Trennebene, nur bei inneren Knoten
        float split = 0.f;                            // Lage der Trennebene auf dieser Achse
        std::unique_ptr<Node> left, right;            // Objekte mit max < split bzw. min > split auf der Achse
        std::vector<const SceneObject *> objects;     // Objekte, die die Ebene beruehren, im Blatt alle
    };

    Strategy strategy;
    size_t max_leaf_size;
    std::unique_ptr<Node> root;
    Info build_info;

    // region ist der Raumbereich des Knotens: die Box aller Objekte bei der Wurzel, danach die Haelfte des Bereichs
    // des Elternknotens. Nur die Strategie Middle teilt ihn, die Box des Knotens selbst ist enger und dient der Suche.
    std::unique_ptr<Node> build(const std::vector<Item> &items, const BoundingBox &region, size_t depth);

    // waehlt Achse und Lage der Trennebene, false wenn der Knoten ein Blatt bleibt
    bool choose_split(const Node &node, const std::vector<Item> &items, const BoundingBox &region, int &axis, float &split) const;
    bool choose_sah_split(const Node &node, const std::vector<Item> &items, int &axis, float &split) const;

    void collect(const Node &node, size_t level, size_t max_level, std::vector<Level> *levels, std::vector<NodeBox> *boxes) const;
    // inverse ist der Kehrwert der Richtung des Strahls fuer die Slab-Tests, er wird einmal je Suche berechnet
    void nearest_in(const Node &node, const Ray3df &ray, const Vector3df &inverse, float &nearest_t,
                    Intersection_Context<float, 3> &result, const SceneObject *&nearest, Counters &counters) const;
    bool any_in(const Node &node, const Ray3df &ray, const Vector3df &inverse, float max_t, Counters &counters) const;
};

#endif
