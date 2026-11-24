#include "scene.h"
#include <limits>

void Scene::add(std::unique_ptr<SceneObject> object) {
    this->tree.reset();
    this->objects.push_back(std::move(object));
}

void Scene::build_kd_tree(KDTree::Strategy strategy, size_t max_leaf_size) {
    std::vector<const SceneObject *> pointers;
    pointers.reserve(this->objects.size());
    for(const auto &object : this->objects)
        pointers.push_back(object.get());
    this->tree = std::make_unique<KDTree>(pointers, strategy, max_leaf_size);
}

const SceneObject *Scene::nearest_hit(const Ray3df &ray, Intersection_Context<float, 3> &result) {
    if(this->objects.empty())
        return nullptr;
    ++this->nearest_queries;

    const SceneObject *nearest = nullptr;
    if(this->tree) {
        KDTree::Counters counters;
        nearest = this->tree->nearest(ray, result, counters);
        this->intersection_tests += counters.object_tests;
        this->intersections_found += counters.hits;
        this->box_tests += counters.box_tests;
    } else {
        this->intersection_tests += this->objects.size();

        Intersection_Context<float, 3> context;
        float t = std::numeric_limits<float>::max();
        for(const auto &object : this->objects) {
            if(object->intersects(ray, context)) {
                ++this->intersections_found;
                if(context.t > 0.f && context.t < t) {
                    t = context.t;
                    result = context;
                    nearest = object.get();
                }
            }
        }
    }

    // erst fuer das naechste Objekt die Normale fuer die Beleuchtung bestimmen
    if(nearest != nullptr)
        result.normal = nearest->shading_normal(ray, result);
    return nearest;
}

bool Scene::any_hit(const Ray3df &ray, float max_t) {
    ++this->any_queries;

    if(this->tree) {
        KDTree::Counters counters;
        bool hit = this->tree->any(ray, max_t, counters);
        this->intersection_tests += counters.object_tests;
        this->intersections_found += counters.hits;
        this->box_tests += counters.box_tests;
        return hit;
    }

    Intersection_Context<float, 3> context;
    for(size_t i = 0; i < this->objects.size(); ++i) {
        if(this->objects[i]->intersects(ray, context)) {
            ++this->intersections_found;
            if(context.t > 0.f && context.t < max_t) {
                this->intersection_tests += i + 1;
                return true;
            }
        }
    }
    this->intersection_tests += this->objects.size();
    return false;
}
