#ifndef BOUNDING_BOX_H
#define BOUNDING_BOX_H

#include "geometry.h"
#include <limits>

// Achsenparalleler Quader aus kleinster und groesster Ecke (Bounding Box). Anders als AxisAlignedBoundingBox
// aus dem Labor, die Mittelpunkt und halbe Kantenlaenge speichert, liegen die Grenzen exakt vor. Das braucht
// der k-d-Baum: ein Objekt darf auch durch Rundung nie ausserhalb der Box seines Knotens liegen.
// Eine Box ohne Inhalt hat min = +unendlich und max = -unendlich und waechst mit extend und merge.
class BoundingBox {
public:
    Vector3df min = {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity()};
    Vector3df max = {-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};

    // leere Box
    BoundingBox() = default;

    // Box mit den gegebenen Ecken, in jeder Koordinate muss min <= max gelten
    BoundingBox(Vector3df min, Vector3df max) : min(min), max(max) {}

    // true, wenn die Box nichts enthaelt
    bool empty() const;

    // vergroessert die Box so weit, dass sie den Punkt enthaelt
    void extend(Vector3df point);

    // vergroessert die Box so weit, dass sie auch die andere Box enthaelt
    void merge(const BoundingBox &other);

    Vector3df center() const;

    // Kantenlaengen in x, y und z, bei einer leeren Box (0, 0, 0)
    Vector3df extent() const;

    // Achse (0 = x, 1 = y, 2 = z) mit der groessten Kantenlaenge
    int longest_axis() const;

    // Summe der Flaechen aller sechs Seiten, bei einer leeren Box 0
    float surface_area() const;

    // true, wenn der Punkt in der Box liegt, die Seiten gehoeren dazu
    bool contains(Vector3df point) const;

    // Slab-Test: schneidet der Strahl die Box fuer ein t mit 0 <= t <= max_t? Jedes Paar paralleler Seiten
    // schneidet vom Strahl ein Intervall von t ab, der Strahl trifft die Box, wenn sich die drei Intervalle
    // und [0, max_t] ueberlappen. t_enter ist der kleinste Abstand, bei dem der Strahl in der Box ist, bei einem
    // Ursprung in der Box 0. Das Ende des Intervalls wird um den Rundungsfehler von drei Gleitkommaoperationen
    // vergroessert, damit ein Treffer genau auf der Seite nicht verloren geht.
    bool intersects(const Ray3df &ray, float max_t, float &t_enter) const;

    // wie oben, aber mit dem Kehrwert der Richtung (1 / direction in jeder Koordinate). Der Kehrwert haengt nur vom
    // Strahl ab und wird fuer viele Boxen gebraucht, so entfallen die sechs Divisionen je Box. Ist die Richtung in
    // einer Koordinate 0, ist der Kehrwert unendlich und der Strahl liegt in dieser Achse entweder immer oder nie
    // zwischen den Seiten. Das liefert die Gleitkommarechnung von selbst, ein Strahl genau auf einer Seite
    // (0 mal unendlich ergibt keine Zahl) gilt als innen. Das setzt +unendlich voraus, den Kehrwert daher mit
    // inverse_direction bilden.
    bool intersects(const Vector3df &origin, const Vector3df &inverse_direction, float max_t, float &t_enter) const;
};

// Kehrwert der Richtung fuer den Slab-Test. Eine Komponente -0 wird vorher zu +0, sonst waere ihr Kehrwert
// -unendlich und ein Strahl genau auf einer Seite der Box faende von der anderen Seite her keinen Eintritt.
inline Vector3df inverse_direction(const Vector3df &direction) {
    return {1.f / (direction.vector[0] + 0.f), 1.f / (direction.vector[1] + 0.f), 1.f / (direction.vector[2] + 0.f)};
}

#endif
