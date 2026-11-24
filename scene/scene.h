#ifndef SCENE_H
#define SCENE_H

#include "kd_tree.h"
#include "light.h"
#include "scene_object.h"
#include <cstdint>
#include <memory>
#include <vector>

// Alle Objekte und Lichtquellen sowie die beiden Suchen, die ein Strahl in der Szene braucht.
// Ohne k-d-Baum sind beide Suchen Brute Force ueber alle Objekte. Nach build_kd_tree suchen sie im Baum.
class Scene {
public:
    std::vector<std::unique_ptr<SceneObject>> objects;
    std::vector<PointLight> lights;

    float ray_bias = 0.01f;   // Abstand, um den Schatten- und Folgestrahlen von der Oberflaeche weg starten (abhaengig vom Massstab der Szene)

    // Zaehler fuer die Auswertung: Aufrufe der beiden Suchen, durchgefuehrte Schnitttests mit Objekten,
    // dabei gefundene Schnittpunkte und Slab-Tests mit den Boxen des k-d-Baums
    uint64_t nearest_queries = 0;
    uint64_t any_queries = 0;
    uint64_t intersection_tests = 0;
    uint64_t intersections_found = 0;
    uint64_t box_tests = 0;

    // fuegt das Objekt hinzu und verwirft einen gebauten Baum, er kennt das Objekt nicht
    void add(std::unique_ptr<SceneObject> object);

    // baut den k-d-Baum ueber alle Objekte. Danach nutzen nearest_hit und any_hit den Baum, bis ein Objekt dazukommt.
    void build_kd_tree(KDTree::Strategy strategy, size_t max_leaf_size);

    // der gebaute Baum oder nullptr
    const KDTree *kd_tree() const { return this->tree.get(); }

    // naechster Treffer mit t > 0. context.normal ist danach die Normale fuer die Beleuchtung.
    // nullptr, wenn der Strahl nichts trifft.
    const SceneObject *nearest_hit(const Ray3df &ray, Intersection_Context<float, 3> &context);

    // Schattentest: true, sobald irgendein Objekt den Strahl mit 0 < t < max_t schneidet (bricht beim ersten Treffer ab)
    bool any_hit(const Ray3df &ray, float max_t);

private:
    std::unique_ptr<KDTree> tree;
};

#endif
