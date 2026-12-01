#include "bounding_box.h"
#include <algorithm>
#include <utility>

namespace {

// 1 + 2 gamma(3) mit gamma(n) = n eps / (1 - n eps) und eps = 2^-24 (Pharr, Jakob, Humphreys: Physically Based Rendering)
const float ROUNDING = 1.f + 2.f * (3.f * 5.9604645e-8f) / (1.f - 3.f * 5.9604645e-8f);

}

// In den Suchfunktionen greift der Code direkt auf das Feld vector zu. Vector::operator[] ist in math.cc
// instanziiert und wird bei jedem Zugriff als Funktion aufgerufen. Im Slab-Test waeren das 27 Aufrufe.
bool BoundingBox::empty() const {
    return this->min.vector[0] > this->max.vector[0] || this->min.vector[1] > this->max.vector[1] || this->min.vector[2] > this->max.vector[2];
}

void BoundingBox::extend(Vector3df point) {
    for(size_t axis = 0; axis < 3; ++axis) {
        this->min[axis] = std::min(this->min[axis], point[axis]);
        this->max[axis] = std::max(this->max[axis], point[axis]);
    }
}

void BoundingBox::merge(const BoundingBox &other) {
    for(size_t axis = 0; axis < 3; ++axis) {
        this->min[axis] = std::min(this->min[axis], other.min[axis]);
        this->max[axis] = std::max(this->max[axis], other.max[axis]);
    }
}

Vector3df BoundingBox::center() const {
    return 0.5f * (this->min + this->max);
}

Vector3df BoundingBox::extent() const {
    if(this->empty())
        return {0.f, 0.f, 0.f};
    return this->max - this->min;
}

int BoundingBox::longest_axis() const {
    Vector3df size = this->extent();
    int axis = 0;
    for(int i = 1; i < 3; ++i) {
        if(size[i] > size[axis])
            axis = i;
    }
    return axis;
}

float BoundingBox::surface_area() const {
    Vector3df size = this->extent();
    return 2.f * (size[0] * size[1] + size[1] * size[2] + size[2] * size[0]);
}

bool BoundingBox::contains(Vector3df point) const {
    return point[0] >= this->min[0] && point[0] <= this->max[0]
        && point[1] >= this->min[1] && point[1] <= this->max[1]
        && point[2] >= this->min[2] && point[2] <= this->max[2];
}

bool BoundingBox::intersects(const Ray3df &ray, float max_t, float &t_enter) const {
    Vector3df inverse = inverse_direction(ray.direction);
    return this->intersects(ray.origin, inverse, max_t, t_enter);
}

bool BoundingBox::intersects(const Vector3df &origin, const Vector3df &inverse_direction, float max_t, float &t_enter) const {
    if(this->empty())
        return false;

    // Eine Zahl, die keine ist (Ursprung genau auf einer Seite bei Richtung 0), faellt bei std::max und std::min
    // heraus, weil jeder Vergleich mit ihr falsch ist und das erste Argument bleibt. Die Achse schraenkt dann nichts ein,
    // sofern der Kehrwert +unendlich ist (siehe inverse_direction).
    float t0 = 0.f, t1 = max_t;
    for(size_t axis = 0; axis < 3; ++axis) {
        float near = (this->min.vector[axis] - origin.vector[axis]) * inverse_direction.vector[axis];
        float far = (this->max.vector[axis] - origin.vector[axis]) * inverse_direction.vector[axis];
        if(near > far)
            std::swap(near, far);
        far *= ROUNDING;

        t0 = std::max(t0, near);
        t1 = std::min(t1, far);
        if(t0 > t1)
            return false;
    }
    t_enter = t0;
    return true;
}
