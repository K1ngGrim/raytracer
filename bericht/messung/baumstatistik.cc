// Auswertung des k-d-Baums fuer den Bericht. Baut den Baum fuer die Testszene mit allen Strategien und schreibt
// CSV-Dateien und Rohdaten fuer die Abbildungen in das angegebene Verzeichnis.
// Aufruf:  baumstatistik szene.obj ausgabeverzeichnis
#include "../../io/obj_loader.h"
#include "../../math/median_of_medians.h"
#include "../../render/camera.h"
#include "../../scene/scene.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace {

struct Variant {
    const char *name;
    bool tree;
    KDTree::Strategy strategy;
};
const Variant VARIANTS[] = {{"brute", false, KDTree::Strategy::Median}, {"middle", true, KDTree::Strategy::Middle},
                            {"median", true, KDTree::Strategy::Median}, {"sah", true, KDTree::Strategy::SAH}};

double milliseconds_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

double median_of(std::vector<double> values) {
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

// Kamera wie in raytracer.cc: aus der Box der Szene, damit die Strahlen denen der Messungen entsprechen
Camera make_camera(int width, int height, const BoundingBox &box) {
    Vector3df center = box.center(), extent = box.extent();
    float radius = 0.5f * std::max({extent[0], extent[1], extent[2]});
    float fov = 40.f;
    float distance = 1.05f * radius / std::sin(fov * float(M_PI) / 360.f);
    Vector3df direction = {0.f, std::sin(30.f * float(M_PI) / 180.f), -std::cos(30.f * float(M_PI) / 180.f)};
    Camera camera(width, height);
    camera.place(center + distance * direction, center, fov);
    return camera;
}

// Szene mit den Dreiecken aus subset, jeweils mit einer Suchstruktur
void fill(Scene &scene, const std::vector<const TriangleObject *> &subset) {
    for(const TriangleObject *triangle : subset)
        scene.add(make_triangle(TriangleMethod::MoellerTrumbore, triangle->geometry(), triangle->material));
}

}

int main(int argc, char **argv) {
    if(argc < 3) {
        printf("Usage: baumstatistik szene.obj ausgabeverzeichnis\n");
        return 1;
    }
    std::string out = argv[2];

    Scene full;
    Vector3df lo = {0.f, 0.f, 0.f}, hi = {0.f, 0.f, 0.f};
    if(!load_obj(argv[1], full, TriangleMethod::MoellerTrumbore, lo, hi))
        return 1;
    std::vector<const TriangleObject *> all;
    BoundingBox scene_box;
    for(const auto &object : full.objects) {
        all.push_back(static_cast<const TriangleObject *>(object.get()));
        scene_box.merge(object->bounds());
    }

    // ---- Kennzahlen, Verteilung auf die Ebenen und Boxen der obersten Ebenen
    FILE *baum = fopen((out + "/baum.csv").c_str(), "w");
    FILE *ebenen = fopen((out + "/ebenen.csv").c_str(), "w");
    FILE *boxen = fopen((out + "/boxen.csv").c_str(), "w");
    fprintf(baum, "strategie,blatt,objekte,knoten,blaetter,tiefe,haengend,groesstes_blatt,bauen_ms\n");
    fprintf(ebenen, "strategie,ebene,knoten,objekte\n");
    fprintf(boxen, "strategie,ebene,minx,miny,minz,maxx,maxy,maxz\n");
    for(const Variant &variant : VARIANTS) {
        if(!variant.tree)
            continue;
        for(size_t leaf : {1u, 2u, 4u, 8u, 16u, 32u, 64u}) {
            std::vector<double> times;
            for(int run = 0; run < 5; ++run) {
                auto start = std::chrono::steady_clock::now();
                full.build_kd_tree(variant.strategy, leaf);
                times.push_back(milliseconds_since(start));
            }
            const KDTree::Info &info = full.kd_tree()->info();
            fprintf(baum, "%s,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%.3f\n", variant.name, leaf, info.objects, info.nodes, info.leaves, info.depth,
                    info.spanning, info.largest_leaf, median_of(times));
        }
        full.build_kd_tree(variant.strategy, 16);
        size_t level_number = 0;
        for(const KDTree::Level &level : full.kd_tree()->levels())
            fprintf(ebenen, "%s,%zu,%zu,%zu\n", variant.name, level_number++, level.nodes, level.objects);
        for(const KDTree::NodeBox &node : full.kd_tree()->node_boxes(6))
            fprintf(boxen, "%s,%zu,%f,%f,%f,%f,%f,%f\n", variant.name, node.level, node.box.min[0], node.box.min[1], node.box.min[2],
                    node.box.max[0], node.box.max[1], node.box.max[2]);
    }
    fclose(baum);
    fclose(ebenen);
    fclose(boxen);

    // ---- Schnitttests je Pixel der Primaerstrahlen als Rohdaten fuer die Heatmaps (uint32, Zeile fuer Zeile)
    const int heat_w = 640, heat_h = 480;
    Camera heat_camera = make_camera(heat_w, heat_h, scene_box);
    for(const Variant &variant : VARIANTS) {
        if(!variant.tree)
            continue;
        full.build_kd_tree(variant.strategy, 16);
        std::vector<uint32_t> tests(size_t(heat_w) * size_t(heat_h));
        Intersection_Context<float, 3> context;
        for(int y = 0; y < heat_h; ++y) {
            for(int x = 0; x < heat_w; ++x) {
                uint64_t before = full.intersection_tests;
                full.nearest_hit(heat_camera.primary_ray(float(x), float(y)), context);
                tests[size_t(y) * heat_w + x] = uint32_t(full.intersection_tests - before);
            }
        }
        FILE *heat = fopen((out + "/heat_" + variant.name + ".bin").c_str(), "wb");
        fwrite(tests.data(), sizeof(uint32_t), tests.size(), heat);
        fclose(heat);
    }

    // ---- Schnitttests je Strahl in Abhaengigkeit von der Zahl der Dreiecke (zufaellige Teilmengen der Szene)
    FILE *skalierung = fopen((out + "/skalierung.csv").c_str(), "w");
    fprintf(skalierung, "dreiecke,strategie,tests_je_strahl,boxen_je_strahl,bauen_ms\n");
    std::vector<const TriangleObject *> shuffled = all;
    std::mt19937 generator(12345);
    std::shuffle(shuffled.begin(), shuffled.end(), generator);
    const int ray_w = 160, ray_h = 120;
    Camera ray_camera = make_camera(ray_w, ray_h, scene_box);   // feste Kamera, die Teilmengen liegen alle in der Box der ganzen Szene
    for(size_t count = all.size(); count >= 140; count /= 2) {
        std::vector<const TriangleObject *> subset(shuffled.begin(), shuffled.begin() + count);
        for(const Variant &variant : VARIANTS) {
            Scene scene;
            fill(scene, subset);
            double build_ms = 0.0;
            if(variant.tree) {
                auto start = std::chrono::steady_clock::now();
                scene.build_kd_tree(variant.strategy, 16);
                build_ms = milliseconds_since(start);
            }
            Intersection_Context<float, 3> context;
            for(int y = 0; y < ray_h; ++y)
                for(int x = 0; x < ray_w; ++x)
                    scene.nearest_hit(ray_camera.primary_ray(float(x), float(y)), context);
            double rays = double(ray_w) * ray_h;
            fprintf(skalierung, "%zu,%s,%.3f,%.3f,%.3f\n", count, variant.name, double(scene.intersection_tests) / rays,
                    double(scene.box_tests) / rays, build_ms);
        }
    }
    fclose(skalierung);

    // ---- Kosten eines Schnitttests mit einem Dreieck und eines Slab-Tests, gemessen mit den Primaerstrahlen der Szene.
    // Das Verhaeltnis legt die Kosten fuer die Surface Area Heuristic fest (scene/kd_tree.cc).
    {
        Camera cost_camera = make_camera(640, 480, scene_box);
        std::vector<Ray3df> rays;
        for(int i = 0; i < 2000; ++i)
            rays.push_back(cost_camera.primary_ray(float((i * 37) % 640), float((i * 91) % 480)));

        full.build_kd_tree(KDTree::Strategy::Median, 16);
        std::vector<BoundingBox> node_boxes;
        for(const KDTree::NodeBox &node : full.kd_tree()->node_boxes(64))
            node_boxes.push_back(node.box);

        uint64_t object_hits = 0, box_hits = 0, object_tests = 0, box_tests = 0;
        Intersection_Context<float, 3> context;
        auto start = std::chrono::steady_clock::now();
        for(const Ray3df &ray : rays) {
            for(const auto &object : full.objects) {
                object_hits += object->intersects(ray, context) ? 1 : 0;
                ++object_tests;
            }
        }
        double object_ns = milliseconds_since(start) * 1e6 / double(object_tests);

        // Slab-Test, wie ihn der Baum nutzt: der Kehrwert der Richtung ist je Strahl einmal berechnet
        start = std::chrono::steady_clock::now();
        float t_enter = 0.f;
        for(int repeat = 0; repeat < 10; ++repeat) {
            for(const Ray3df &ray : rays) {
                Vector3df inverse = {1.f / ray.direction[0], 1.f / ray.direction[1], 1.f / ray.direction[2]};
                for(const BoundingBox &box : node_boxes) {
                    box_hits += box.intersects(ray.origin, inverse, std::numeric_limits<float>::max(), t_enter) ? 1 : 0;
                    ++box_tests;
                }
            }
        }
        double box_ns = milliseconds_since(start) * 1e6 / double(box_tests);

        // Slab-Test mit dem Kehrwert in jedem Aufruf, also drei Divisionen je Box
        uint64_t division_hits = 0, division_tests = 0;
        start = std::chrono::steady_clock::now();
        for(int repeat = 0; repeat < 10; ++repeat) {
            for(const Ray3df &ray : rays) {
                for(const BoundingBox &box : node_boxes) {
                    division_hits += box.intersects(ray, std::numeric_limits<float>::max(), t_enter) ? 1 : 0;
                    ++division_tests;
                }
            }
        }
        double division_ns = milliseconds_since(start) * 1e6 / double(division_tests);

        FILE *kosten = fopen((out + "/kosten.csv").c_str(), "w");
        fprintf(kosten, "dreieck_ns,box_ns,box_division_ns,verhaeltnis,treffer_dreieck,treffer_box,treffer_box_division\n");
        fprintf(kosten, "%.3f,%.3f,%.3f,%.3f,%llu,%llu,%llu\n", object_ns, box_ns, division_ns, box_ns / object_ns,
                (unsigned long long) object_hits, (unsigned long long) box_hits, (unsigned long long) division_hits);
        fclose(kosten);
    }

    // ---- Auswahl des Medians: Median of Medians gegen std::nth_element und Sortieren
    FILE *auswahl = fopen((out + "/auswahl.csv").c_str(), "w");
    fprintf(auswahl, "n,median_of_medians_us,nth_element_us,sort_us\n");
    for(size_t n : {1000u, 4000u, 16000u, 64000u, 256000u, 1000000u}) {
        std::vector<float> values(n);
        std::uniform_real_distribution<float> distribution(-100.f, 100.f);
        for(float &v : values)
            v = distribution(generator);
        double result[3];
        for(int method = 0; method < 3; ++method) {
            std::vector<double> times;
            for(int run = 0; run < 7; ++run) {
                std::vector<float> copy = values;
                auto start = std::chrono::steady_clock::now();
                if(method == 0)       nth_element_median_of_medians(copy.begin(), copy.begin() + n / 2, copy.end());
                else if(method == 1)  std::nth_element(copy.begin(), copy.begin() + n / 2, copy.end());
                else                  std::sort(copy.begin(), copy.end());
                times.push_back(milliseconds_since(start) * 1000.0);
            }
            result[method] = median_of(times);
        }
        fprintf(auswahl, "%zu,%.1f,%.1f,%.1f\n", n, result[0], result[1], result[2]);
    }
    fclose(auswahl);
    printf("fertig: %s\n", out.c_str());
    return 0;
}
