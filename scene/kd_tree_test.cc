#include "kd_tree.h"
#include "gtest/gtest.h"
#include <cmath>
#include <cstdlib>
#include <vector>

namespace {

float random_in(float min, float max) {
  return min + (max - min) * float(rand()) / float(RAND_MAX);
}

Vector3df random_point(float min, float max) {
  return {random_in(min, max), random_in(min, max), random_in(min, max)};
}

// Objekte, die der Test besitzt, und die Zeiger darauf fuer den Baum
struct ObjectSet {
  std::vector<std::unique_ptr<SceneObject>> owned;
  std::vector<const SceneObject *> pointers;

  void add(std::unique_ptr<SceneObject> object) {
    this->pointers.push_back(object.get());
    this->owned.push_back(std::move(object));
  }

  void add_triangle(Triangle3df triangle) {
    this->add(make_triangle(TriangleMethod::MoellerTrumbore, triangle, Material::matte({1.f, 1.f, 1.f})));
  }

  void add_sphere(Vector3df center, float radius) {
    this->add(std::make_unique<SphereObject>(Sphere3df(center, radius), Material::matte({1.f, 1.f, 1.f})));
  }
};

// zufaellige kleine Dreiecke in einem Wuerfel
ObjectSet random_triangles(int count, float size = 20.f, float edge = 1.5f) {
  ObjectSet set;
  for (int i = 0; i < count; ++i) {
    Vector3df a = random_point(-size, size);
    set.add_triangle(Triangle3df(a, a + random_point(-edge, edge), a + random_point(-edge, edge)));
  }
  return set;
}

// Suche ohne Baum: naechster Treffer mit t > 0, bei gleichem t gewinnt das erste Objekt
const SceneObject *brute_nearest(const ObjectSet &set, const Ray3df &ray, float &t_nearest) {
  const SceneObject *nearest = nullptr;
  t_nearest = std::numeric_limits<float>::max();
  Intersection_Context<float, 3> context;
  for (const SceneObject *object : set.pointers) {
    if (object->intersects(ray, context) && context.t > 0.f && context.t < t_nearest) {
      t_nearest = context.t;
      nearest = object;
    }
  }
  return nearest;
}

const KDTree::Strategy STRATEGIES[] = {KDTree::Strategy::Middle, KDTree::Strategy::Median, KDTree::Strategy::SAH};

const char *name_of(KDTree::Strategy strategy) {
  return strategy == KDTree::Strategy::Middle ? "Middle" : (strategy == KDTree::Strategy::Median ? "Median" : "SAH");
}

// Der Baum muss fuer jeden Strahl dasselbe finden wie die Brute-Force-Suche
void expect_same_as_brute_force(const ObjectSet &set, const KDTree &tree, const Ray3df &ray, const char *what) {
  float expected_t;
  const SceneObject *expected = brute_nearest(set, ray, expected_t);

  KDTree::Counters counters;
  Intersection_Context<float, 3> context;
  const SceneObject *found = tree.nearest(ray, context, counters);

  ASSERT_EQ(expected == nullptr, found == nullptr) << what;
  if (expected != nullptr)   // bei gleichem Abstand (Dreiecke in einer Ebene) darf ein anderes Objekt gewinnen
    EXPECT_NEAR(expected_t, context.t, 1e-5f * (1.f + expected_t)) << what;

  // Schattentest: bei max_t kurz vor und kurz hinter dem naechsten Treffer sowie bei festen Grenzen
  std::vector<float> limits = {0.5f, 10.f, 1000.f};
  if (expected != nullptr) {
    limits.push_back(expected_t * (1.f - 1e-4f));
    limits.push_back(expected_t * (1.f + 1e-4f));
  }
  for (float max_t : limits) {
    bool any = tree.any(ray, max_t, counters);
    EXPECT_EQ(expected != nullptr && expected_t < max_t, any) << what << ", max_t " << max_t;
  }
}

// ---------------------------------------------------------------- Aufbau

TEST(KD_TREE, EmptyTreeFindsNothing) {
  ObjectSet set;
  KDTree tree(set.pointers);

  KDTree::Counters counters;
  Intersection_Context<float, 3> context;
  EXPECT_EQ(nullptr, tree.nearest(Ray3df{{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}}, context, counters));
  EXPECT_FALSE( tree.any(Ray3df{{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}}, 10.f, counters) );
  EXPECT_EQ(0u, tree.info().nodes);
  EXPECT_TRUE( tree.bounds().empty() );
  EXPECT_EQ(0u, counters.box_tests);
}

TEST(KD_TREE, FewObjectsStayInOneLeaf) {
  ObjectSet set = random_triangles(10);
  KDTree tree(set.pointers, KDTree::Strategy::Median, 16);

  EXPECT_EQ(1u, tree.info().nodes);
  EXPECT_EQ(1u, tree.info().leaves);
  EXPECT_EQ(1u, tree.info().depth);
  EXPECT_EQ(10u, tree.info().largest_leaf);
}

TEST(KD_TREE, EveryObjectIsStoredExactlyOnce) {
  for (KDTree::Strategy strategy : STRATEGIES) {
    ObjectSet set = random_triangles(700);
    KDTree tree(set.pointers, strategy, 8);
    EXPECT_EQ(700u, tree.info().objects) << name_of(strategy);
    EXPECT_EQ(700u, tree.info().stored) << name_of(strategy);
    EXPECT_GT(tree.info().nodes, 1u) << name_of(strategy);
  }
}

TEST(KD_TREE, RootBoxContainsAllObjects) {
  ObjectSet set = random_triangles(300);
  KDTree tree(set.pointers);

  BoundingBox box = tree.bounds();
  for (const SceneObject *object : set.pointers) {
    EXPECT_TRUE( box.contains(object->bounds().min) );
    EXPECT_TRUE( box.contains(object->bounds().max) );
  }
}

TEST(KD_TREE, LeavesRespectTheMaximumSize) {
  ObjectSet set = random_triangles(2000);
  for (size_t max_leaf : {1u, 4u, 16u}) {
    KDTree tree(set.pointers, KDTree::Strategy::Median, max_leaf);
    EXPECT_LE(tree.info().largest_leaf, std::max<size_t>(max_leaf, 20u)) << max_leaf;   // wenige Objekte koennen am Knoten haengen und ein Blatt aufblaehen
  }
}

TEST(KD_TREE, MedianSplitsIntoHalvesAndStaysShallow) {
  // 1024 kleine Dreiecke auf einer Linie: der Median teilt sie in zwei gleich grosse Haelften
  ObjectSet set;
  for (int i = 0; i < 1024; ++i) {
    float x = float(i);
    set.add_triangle(Triangle3df({x, 0.f, 0.f}, {x + 0.5f, 0.f, 0.f}, {x, 0.5f, 0.f}));
  }
  KDTree tree(set.pointers, KDTree::Strategy::Median, 16);

  // 1024 / 16 = 64 Blaetter, also etwa 7 Ebenen
  EXPECT_LE(tree.info().depth, 8u);
  EXPECT_GE(tree.info().depth, 7u);
  EXPECT_LE(tree.info().spanning, tree.info().nodes);   // je Knoten haengt hoechstens das Objekt am Median
}

TEST(KD_TREE, MiddleSplitIsDeeperThanMedianForClusteredObjects) {
  // alle Dreiecke liegen dicht beieinander bis auf eines weit weg: die Mitte der Box trifft den Haufen nicht
  ObjectSet set;
  for (int i = 0; i < 256; ++i) {
    float x = 0.001f * float(i);
    set.add_triangle(Triangle3df({x, 0.f, 0.f}, {x + 0.0005f, 0.f, 0.f}, {x, 0.0005f, 0.f}));
  }
  set.add_triangle(Triangle3df({1000.f, 0.f, 0.f}, {1000.5f, 0.f, 0.f}, {1000.f, 0.5f, 0.f}));

  KDTree middle(set.pointers, KDTree::Strategy::Middle, 8);
  KDTree median(set.pointers, KDTree::Strategy::Median, 8);
  EXPECT_GT(middle.info().depth, median.info().depth);
}

TEST(KD_TREE, LevelsAndNodeBoxesDescribeTheTree) {
  ObjectSet set = random_triangles(500);
  KDTree tree(set.pointers, KDTree::Strategy::Median, 8);

  std::vector<KDTree::Level> levels = tree.levels();
  ASSERT_EQ(tree.info().depth, levels.size());
  size_t nodes = 0, objects = 0;
  for (const KDTree::Level &level : levels) {
    nodes += level.nodes;
    objects += level.objects;
  }
  EXPECT_EQ(tree.info().nodes, nodes);
  EXPECT_EQ(tree.info().stored, objects);
  EXPECT_EQ(1u, levels[0].nodes);

  // die Boxen bis Ebene 2: eine Wurzel und hoechstens zwei plus vier Knoten, jede Box liegt in der Wurzelbox
  std::vector<KDTree::NodeBox> boxes = tree.node_boxes(2);
  EXPECT_GE(boxes.size(), 3u);
  EXPECT_LE(boxes.size(), 7u);
  for (const KDTree::NodeBox &entry : boxes) {
    EXPECT_LE(entry.level, 2u);
    EXPECT_TRUE( tree.bounds().contains(entry.box.min) );
    EXPECT_TRUE( tree.bounds().contains(entry.box.max) );
  }
}

TEST(KD_TREE, ListOfAnInnerNodeIsSkippedWhenTheRayMissesItsBox) {
  // kleine Dreiecke in z = 0 links (x = 0 bis 15,5) und rechts (x = 80 bis 95,5) der Mitte, dazu ein grosses in z = -5,
  // das die Trennebene bei x = 48 ueberspannt und deshalb als einziges Objekt am Wurzelknoten haengt
  ObjectSet set;
  for (int i = 0; i < 32; ++i) {
    float x = 0.5f * float(i) + (i < 16 ? 0.f : 72.f);
    set.add_triangle(Triangle3df({x, 0.f, 0.f}, {x + 0.4f, 0.f, 0.f}, {x, 0.4f, 0.f}, {0.f, 0.f, 1.f}));
  }
  set.add_triangle(Triangle3df({0.f, 40.f, -5.f}, {96.f, 40.f, -5.f}, {0.f, 60.f, -5.f}, {0.f, 0.f, 1.f}));
  KDTree tree(set.pointers, KDTree::Strategy::Middle, 8);
  ASSERT_EQ(1u, tree.levels()[0].objects);   // an der Wurzel haengt nur das grosse Dreieck

  Intersection_Context<float, 3> context;
  KDTree::Counters between;   // Strahl in der Wurzelbox, aber weder bei den kleinen noch beim grossen Dreieck
  EXPECT_EQ(nullptr, tree.nearest(Ray3df{{10.f, 25.f, 5.f}, {0.f, 0.f, -1.f}}, context, between));
  EXPECT_EQ(0u, between.object_tests);

  KDTree::Counters through;   // Strahl durch das grosse Dreieck
  ASSERT_NE(nullptr, tree.nearest(Ray3df{{10.f, 50.f, 5.f}, {0.f, 0.f, -1.f}}, context, through));
  EXPECT_GE(through.object_tests, 1u);
  EXPECT_NEAR(10.f, context.t, 0.01f);   // von z = 5 bis z = -5
}

TEST(KD_TREE, SahDoesNotSplitTwoObjects) {
  ObjectSet set = random_triangles(2);
  KDTree tree(set.pointers, KDTree::Strategy::SAH);
  EXPECT_EQ(1u, tree.info().nodes);
}

// ---------------------------------------------------------------- Ergebnis wie bei Brute Force

TEST(KD_TREE, RandomRaysFindTheSameAsBruteForce) {
  for (KDTree::Strategy strategy : STRATEGIES) {
    for (size_t max_leaf : {1u, 4u, 16u}) {
      ObjectSet set = random_triangles(400);
      KDTree tree(set.pointers, strategy, max_leaf);

      for (int i = 0; i < 400; ++i) {
        Ray3df ray = {random_point(-30.f, 30.f), random_point(-1.f, 1.f)};
        expect_same_as_brute_force(set, tree, ray, name_of(strategy));
      }
    }
  }
}

// Strahlen auf Dreiecke zu, damit es auch viele Treffer gibt
TEST(KD_TREE, RaysAimedAtObjectsFindTheSameAsBruteForce) {
  for (KDTree::Strategy strategy : STRATEGIES) {
    ObjectSet set = random_triangles(400);
    KDTree tree(set.pointers, strategy, 8);

    int hits = 0;
    for (int i = 0; i < 400; ++i) {
      Vector3df target = set.pointers[size_t(rand()) % set.pointers.size()]->bounds().center();
      Vector3df origin = random_point(-40.f, 40.f);
      Ray3df ray = {origin, target - origin};
      expect_same_as_brute_force(set, tree, ray, name_of(strategy));

      float t;
      hits += brute_nearest(set, ray, t) != nullptr ? 1 : 0;
    }
    EXPECT_GT(hits, 300);
  }
}

TEST(KD_TREE, RaysParallelToTheAxesFindTheSameAsBruteForce) {
  for (KDTree::Strategy strategy : STRATEGIES) {
    ObjectSet set = random_triangles(300, 10.f, 2.f);
    KDTree tree(set.pointers, strategy, 8);

    for (int i = 0; i < 300; ++i) {
      Vector3df direction = {0.f, 0.f, 0.f};
      direction[size_t(i % 3)] = (i % 2 == 0) ? 1.f : -1.f;
      Ray3df ray = {random_point(-12.f, 12.f), direction};
      expect_same_as_brute_force(set, tree, ray, name_of(strategy));
    }
  }
}

// Ein Strahl in der Ebene der gemeinsamen Kante zweier Dreiecke, auch mit der Richtungskomponente -0.
// Die Boxen beider Dreiecke beruehren diese Ebene nur, der Strahl muss trotzdem eines davon treffen.
TEST(KD_TREE, RayAlongSharedEdgeWithNegativeZeroDirection) {
  for (KDTree::Strategy strategy : STRATEGIES) {
    ObjectSet set;
    set.add_triangle(Triangle3df({-1.f, 0.f, 0.f}, {0.f, 0.f, 0.f}, {0.f, 1.f, 0.f}));
    set.add_triangle(Triangle3df({0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}));
    KDTree tree(set.pointers, strategy, 1);

    for (float zero : {0.f, -0.f}) {
      Ray3df ray = {{0.f, 0.3f, 5.f}, {zero, 0.f, -1.f}};
      expect_same_as_brute_force(set, tree, ray, name_of(strategy));
      KDTree::Counters counters;
      EXPECT_TRUE( tree.any(ray, 10.f, counters) ) << name_of(strategy) << ", Richtung " << zero;
    }
  }
}

TEST(KD_TREE, SpheresAndTrianglesTogether) {
  for (KDTree::Strategy strategy : STRATEGIES) {
    ObjectSet set = random_triangles(150);
    for (int i = 0; i < 50; ++i)
      set.add_sphere(random_point(-20.f, 20.f), random_in(0.5f, 3.f));
    set.add_sphere({0.f, -10012.f, 0.f}, 10000.f);   // wie die Waende der Kugelszene: Box um fast den ganzen Raum

    KDTree tree(set.pointers, strategy, 8);
    for (int i = 0; i < 300; ++i) {
      Ray3df ray = {random_point(-25.f, 25.f), random_point(-1.f, 1.f)};
      expect_same_as_brute_force(set, tree, ray, name_of(strategy));
    }
  }
}

TEST(KD_TREE, CoplanarTrianglesWithFlatBoxes) {
  // wie die Platte der Testszene: alle Dreiecke in der Ebene y = 0, die Boxen sind flach
  for (KDTree::Strategy strategy : STRATEGIES) {
    ObjectSet set;
    for (int i = 0; i < 200; ++i) {
      float x = random_in(-10.f, 10.f), z = random_in(-10.f, 10.f);
      set.add_triangle(Triangle3df({x, 0.f, z}, {x + 1.f, 0.f, z}, {x, 0.f, z + 1.f}, {0.f, 1.f, 0.f}));
    }
    KDTree tree(set.pointers, strategy, 4);

    for (int i = 0; i < 300; ++i) {
      Vector3df origin = {random_in(-11.f, 11.f), random_in(1.f, 5.f), random_in(-11.f, 11.f)};
      Ray3df ray = {origin, {random_in(-0.3f, 0.3f), -1.f, random_in(-0.3f, 0.3f)}};
      expect_same_as_brute_force(set, tree, ray, name_of(strategy));
    }
  }
}

TEST(KD_TREE, IdenticalTrianglesCannotBeSeparated) {
  // alle Mittelpunkte sind gleich: keine Teilung spaltet ein Objekt ab, der Knoten bleibt ein grosses Blatt
  for (KDTree::Strategy strategy : STRATEGIES) {
    ObjectSet set;
    for (int i = 0; i < 60; ++i)
      set.add_triangle(Triangle3df({-1.f, -1.f, 0.f}, {1.f, -1.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f, 1.f}));
    KDTree tree(set.pointers, strategy, 4);

    EXPECT_EQ(60u, tree.info().stored) << name_of(strategy);
    Ray3df ray = {{0.f, 0.f, 5.f}, {0.f, 0.f, -1.f}};
    expect_same_as_brute_force(set, tree, ray, name_of(strategy));
  }
}

TEST(KD_TREE, LargeTriangleSpanningTheSplitPlaneStaysFindable) {
  // ein grosses Dreieck ueberspannt die Trennebene der kleinen Dreiecke und haengt am Wurzelknoten
  for (KDTree::Strategy strategy : STRATEGIES) {
    ObjectSet set = random_triangles(200, 10.f, 1.f);
    set.add_triangle(Triangle3df({-30.f, -30.f, 3.f}, {30.f, -30.f, 3.f}, {0.f, 40.f, 3.f}, {0.f, 0.f, 1.f}));
    KDTree tree(set.pointers, strategy, 4);

    for (int i = 0; i < 300; ++i) {
      Ray3df ray = {{random_in(-25.f, 25.f), random_in(-25.f, 25.f), 20.f}, {random_in(-0.1f, 0.1f), random_in(-0.1f, 0.1f), -1.f}};
      expect_same_as_brute_force(set, tree, ray, name_of(strategy));
    }
  }
}

// ---------------------------------------------------------------- weniger Schnitttests

TEST(KD_TREE, NeedsFarFewerTestsThanBruteForce) {
  for (KDTree::Strategy strategy : STRATEGIES) {
    ObjectSet set = random_triangles(4000, 40.f, 1.f);
    KDTree tree(set.pointers, strategy, 16);

    KDTree::Counters counters;
    Intersection_Context<float, 3> context;
    for (int i = 0; i < 200; ++i) {
      Vector3df target = set.pointers[size_t(rand()) % set.pointers.size()]->bounds().center();
      Vector3df origin = random_point(-60.f, 60.f);
      tree.nearest(Ray3df{origin, target - origin}, context, counters);
    }

    double tests_per_ray = double(counters.object_tests) / 200.0;
    EXPECT_LT(tests_per_ray, 4000.0 / 10.0) << name_of(strategy);   // weniger als ein Zehntel von Brute Force
    EXPECT_GT(counters.box_tests, 0u);
    EXPECT_GE(counters.object_tests, counters.hits);
  }
}

TEST(KD_TREE, ShadowSearchStopsEarly) {
  ObjectSet set = random_triangles(2000, 20.f, 1.f);
  KDTree tree(set.pointers, KDTree::Strategy::Median, 8);

  // ein Strahl durch die Mitte des Dreiecks, das er trifft: any bricht beim ersten Treffer ab, nearest sucht weiter
  KDTree::Counters any_counters, nearest_counters;
  Intersection_Context<float, 3> context;
  int found = 0;
  for (int i = 0; i < 300 && found < 100; ++i) {
    Vector3df target = set.pointers[size_t(rand()) % set.pointers.size()]->bounds().center();
    Vector3df origin = random_point(-30.f, 30.f);
    Ray3df ray = {origin, target - origin};

    KDTree::Counters one_ray;
    if (tree.any(ray, 1.f, one_ray)) {   // nur Strahlen mit Treffer vergleichen
      any_counters.object_tests += one_ray.object_tests;
      tree.nearest(ray, context, nearest_counters);
      ++found;
    }
  }
  ASSERT_GT(found, 20);
  EXPECT_LE(any_counters.object_tests, nearest_counters.object_tests);
}

}
