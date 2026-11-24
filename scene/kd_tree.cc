#include "kd_tree.h"
#include "../math/median_of_medians.h"
#include <algorithm>
#include <limits>
#include <utility>

namespace {

const size_t MAX_DEPTH = 32;

// Surface Area Heuristic (MacDonald und Booth): Kosten eines Knotens = Kosten des Durchlaufs + Kosten der Tests
// aller Objekte, jeweils gewichtet mit der Wahrscheinlichkeit, dass ein Strahl, der den Knoten trifft, den Teil trifft.
// Diese ist das Verhaeltnis der Oberflaechen. Ein Slab-Test dauert 3.6 ns, ein Test mit einem Dreieck 7.8 ns
// (bericht/messung/baumstatistik.cc), der Durchlauf kostet daher halb so viel wie ein Test. Der genaue Wert
// aendert die Rechenzeit um weniger als 2 Prozent.
const int SAH_CANDIDATES = 16;
const float SAH_TRAVERSAL_COST = 0.5f;
const float SAH_INTERSECTION_COST = 1.f;
const size_t SAH_MIN_OBJECTS = 2;

}

KDTree::KDTree(const std::vector<const SceneObject *> &objects, Strategy strategy, size_t max_leaf_size)
    : strategy(strategy), max_leaf_size(max_leaf_size < 1 ? 1 : max_leaf_size) {
    std::vector<Item> items;
    items.reserve(objects.size());
    for(const SceneObject *object : objects)
        items.push_back({object, object->bounds()});

    this->build_info.objects = items.size();
    if(!items.empty()) {
        BoundingBox scene_box;
        for(const Item &item : items)
            scene_box.merge(item.box);
        this->root = this->build(items, scene_box, 1);
    }
}

BoundingBox KDTree::bounds() const {
    return this->root ? this->root->box : BoundingBox();
}

std::unique_ptr<KDTree::Node> KDTree::build(const std::vector<Item> &items, const BoundingBox &region, size_t depth) {
    auto node = std::make_unique<Node>();
    for(const Item &item : items)
        node->box.merge(item.box);

    ++this->build_info.nodes;
    this->build_info.depth = std::max(this->build_info.depth, depth);

    std::vector<Item> left, right;
    int axis = 0;
    float split = 0.f;
    if(depth < MAX_DEPTH && this->choose_split(*node, items, region, axis, split)) {
        // ein Objekt ganz links der Ebene geht nach links, ganz rechts nach rechts, sonst bleibt es am Knoten
        for(const Item &item : items) {
            if(item.box.max[axis] < split)
                left.push_back(item);
            else if(item.box.min[axis] > split)
                right.push_back(item);
            else {
                node->objects.push_back(item.object);
                node->list_box.merge(item.box);
            }
        }
    }

    if(left.empty() && right.empty()) {
        // Blatt: die Teilung ist nicht gewuenscht oder spaltet kein Objekt ab
        node->objects.clear();
        for(const Item &item : items)
            node->objects.push_back(item.object);
        node->list_box = node->box;
        ++this->build_info.leaves;
        this->build_info.stored += node->objects.size();
        this->build_info.largest_leaf = std::max(this->build_info.largest_leaf, node->objects.size());
        return node;
    }

    node->axis = axis;
    node->split = split;
    this->build_info.spanning += node->objects.size();
    this->build_info.stored += node->objects.size();

    // die beiden Raumbereiche der Teilbaeume: der Bereich an der Trennebene durchgeschnitten
    BoundingBox left_region = region, right_region = region;
    left_region.max[axis] = split;
    right_region.min[axis] = split;
    if(!left.empty())
        node->left = this->build(left, left_region, depth + 1);
    if(!right.empty())
        node->right = this->build(right, right_region, depth + 1);
    return node;
}

bool KDTree::choose_split(const Node &node, const std::vector<Item> &items, const BoundingBox &region, int &axis, float &split) const {
    if(this->strategy == Strategy::SAH)
        return this->choose_sah_split(node, items, axis, split);
    if(items.size() <= this->max_leaf_size)
        return false;

    if(this->strategy == Strategy::Middle) {
        axis = region.longest_axis();
        split = 0.5f * (region.min[axis] + region.max[axis]);
        return true;
    }

    axis = node.box.longest_axis();

    // Median der Mittelpunkte der Objekte auf der Achse
    std::vector<float> centers;
    centers.reserve(items.size());
    for(const Item &item : items)
        centers.push_back(0.5f * (item.box.min[axis] + item.box.max[axis]));
    auto middle = centers.begin() + centers.size() / 2;
    nth_element_median_of_medians(centers.begin(), middle, centers.end());
    split = *middle;
    return true;
}

bool KDTree::choose_sah_split(const Node &node, const std::vector<Item> &items, int &axis, float &split) const {
    if(items.size() <= SAH_MIN_OBJECTS)
        return false;
    float node_area = node.box.surface_area();
    if(node_area <= 0.f)
        return false;

    // Ein Blatt ist die Alternative zu jeder Teilung: alle Objekte werden bei jedem Treffer des Knotens getestet
    float best_cost = SAH_INTERSECTION_COST * float(items.size());
    bool found = false;

    for(int candidate_axis = 0; candidate_axis < 3; ++candidate_axis) {
        // Kandidaten fuer die Ebene liegen gleichmaessig zwischen den Mittelpunkten der Objekte
        float low = std::numeric_limits<float>::infinity(), high = -std::numeric_limits<float>::infinity();
        for(const Item &item : items) {
            float center = 0.5f * (item.box.min[candidate_axis] + item.box.max[candidate_axis]);
            low = std::min(low, center);
            high = std::max(high, center);
        }
        if(!(high > low))
            continue;

        for(int k = 1; k < SAH_CANDIDATES; ++k) {
            float plane = low + (high - low) * float(k) / float(SAH_CANDIDATES);
            BoundingBox left_box, right_box;
            size_t left = 0, right = 0, here = 0;
            for(const Item &item : items) {
                if(item.box.max[candidate_axis] < plane) {
                    ++left;
                    left_box.merge(item.box);
                } else if(item.box.min[candidate_axis] > plane) {
                    ++right;
                    right_box.merge(item.box);
                } else {
                    ++here;
                }
            }
            if(left + right == 0)
                continue;

            // Objekte am Knoten werden bei jedem Treffer des Knotens getestet, die der Teilbaeume nur bei einem Treffer ihrer Box
            float cost = SAH_TRAVERSAL_COST + SAH_INTERSECTION_COST
                         * (float(here) + (float(left) * left_box.surface_area() + float(right) * right_box.surface_area()) / node_area);
            if(cost < best_cost) {
                best_cost = cost;
                axis = candidate_axis;
                split = plane;
                found = true;
            }
        }
    }
    return found;
}

std::vector<KDTree::Level> KDTree::levels() const {
    std::vector<Level> result(this->build_info.depth);
    if(this->root)
        this->collect(*this->root, 0, this->build_info.depth, &result, nullptr);
    return result;
}

std::vector<KDTree::NodeBox> KDTree::node_boxes(size_t max_level) const {
    std::vector<NodeBox> result;
    if(this->root)
        this->collect(*this->root, 0, max_level, nullptr, &result);
    return result;
}

void KDTree::collect(const Node &node, size_t level, size_t max_level, std::vector<Level> *levels, std::vector<NodeBox> *boxes) const {
    if(level > max_level)
        return;
    if(levels != nullptr && level < levels->size()) {
        ++(*levels)[level].nodes;
        (*levels)[level].objects += node.objects.size();
    }
    if(boxes != nullptr)
        boxes->push_back({level, node.box});
    if(node.left)
        this->collect(*node.left, level + 1, max_level, levels, boxes);
    if(node.right)
        this->collect(*node.right, level + 1, max_level, levels, boxes);
}

const SceneObject *KDTree::nearest(const Ray3df &ray, Intersection_Context<float, 3> &result, Counters &counters) const {
    const SceneObject *nearest = nullptr;
    if(this->root) {
        float nearest_t = std::numeric_limits<float>::max();
        Vector3df inverse = {1.f / ray.direction.vector[0], 1.f / ray.direction.vector[1], 1.f / ray.direction.vector[2]};
        this->nearest_in(*this->root, ray, inverse, nearest_t, result, nearest, counters);
    }
    return nearest;
}

void KDTree::nearest_in(const Node &node, const Ray3df &ray, const Vector3df &inverse, float &nearest_t,
                        Intersection_Context<float, 3> &result, const SceneObject *&nearest, Counters &counters) const {
    // Slab-Test: ohne Treffer in der Box oder erst hinter dem bisher naechsten Treffer entfaellt der ganze Teilbaum
    ++counters.box_tests;
    float t_enter;
    if(!node.box.intersects(ray.origin, inverse, nearest_t, t_enter))
        return;

    // zuerst die Seite des Strahlursprungs. Hat sie einen Treffer gebracht, scheitert die andere meist schon am Slab-Test.
    const Node *first = node.left.get(), *second = node.right.get();
    if(ray.direction.vector[node.axis] < 0.f)
        std::swap(first, second);
    if(first != nullptr)
        this->nearest_in(*first, ray, inverse, nearest_t, result, nearest, counters);
    if(second != nullptr)
        this->nearest_in(*second, ray, inverse, nearest_t, result, nearest, counters);

    // die Liste eines inneren Knotens nur testen, wenn der Strahl die Box um sie trifft. Bei einem Blatt ist das
    // die Box des Knotens, die schon getestet wurde.
    bool inner = node.left || node.right;
    if(inner && !node.objects.empty()) {
        ++counters.box_tests;
        if(!node.list_box.intersects(ray.origin, inverse, nearest_t, t_enter))
            return;
    }

    Intersection_Context<float, 3> context;
    for(const SceneObject *object : node.objects) {
        ++counters.object_tests;
        if(object->intersects(ray, context)) {
            ++counters.hits;
            if(context.t > 0.f && context.t < nearest_t) {
                nearest_t = context.t;
                result = context;
                nearest = object;
            }
        }
    }
}

bool KDTree::any(const Ray3df &ray, float max_t, Counters &counters) const {
    if(!this->root)
        return false;
    Vector3df inverse = {1.f / ray.direction.vector[0], 1.f / ray.direction.vector[1], 1.f / ray.direction.vector[2]};
    return this->any_in(*this->root, ray, inverse, max_t, counters);
}

bool KDTree::any_in(const Node &node, const Ray3df &ray, const Vector3df &inverse, float max_t, Counters &counters) const {
    ++counters.box_tests;
    float t_enter;
    if(!node.box.intersects(ray.origin, inverse, max_t, t_enter))
        return false;

    const Node *first = node.left.get(), *second = node.right.get();
    if(ray.direction.vector[node.axis] < 0.f)
        std::swap(first, second);
    if(first != nullptr && this->any_in(*first, ray, inverse, max_t, counters))
        return true;
    if(second != nullptr && this->any_in(*second, ray, inverse, max_t, counters))
        return true;

    bool inner = node.left || node.right;
    if(inner && !node.objects.empty()) {
        ++counters.box_tests;
        if(!node.list_box.intersects(ray.origin, inverse, max_t, t_enter))
            return false;
    }

    Intersection_Context<float, 3> context;
    for(const SceneObject *object : node.objects) {
        ++counters.object_tests;
        if(object->intersects(ray, context)) {
            ++counters.hits;
            if(context.t > 0.f && context.t < max_t)
                return true;
        }
    }
    return false;
}
