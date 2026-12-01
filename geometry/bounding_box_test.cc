#include "bounding_box.h"
#include "gtest/gtest.h"

namespace {

BoundingBox unit_box() {
  return BoundingBox({0.f, 0.f, 0.f}, {1.f, 1.f, 1.f});
}

float inf() {
  return std::numeric_limits<float>::infinity();
}

// ---------------------------------------------------------------- Aufbau

TEST(BOUNDING_BOX, NewBoxIsEmpty) {
  BoundingBox box;
  EXPECT_TRUE( box.empty() );
  EXPECT_FLOAT_EQ(0.f, box.surface_area());
  EXPECT_FALSE( box.contains({0.f, 0.f, 0.f}) );
}

TEST(BOUNDING_BOX, ExtendGrowsToContainPoints) {
  BoundingBox box;
  box.extend({1.f, 2.f, 3.f});
  EXPECT_FALSE( box.empty() );   // ein einzelner Punkt ist eine Box ohne Ausdehnung
  box.extend({-1.f, 5.f, 0.f});

  EXPECT_FLOAT_EQ(-1.f, box.min[0]);
  EXPECT_FLOAT_EQ(2.f, box.min[1]);
  EXPECT_FLOAT_EQ(0.f, box.min[2]);
  EXPECT_FLOAT_EQ(1.f, box.max[0]);
  EXPECT_FLOAT_EQ(5.f, box.max[1]);
  EXPECT_FLOAT_EQ(3.f, box.max[2]);
}

TEST(BOUNDING_BOX, MergeContainsBothBoxes) {
  BoundingBox box = unit_box();
  box.merge(BoundingBox({2.f, -1.f, 0.5f}, {3.f, 0.5f, 4.f}));

  EXPECT_FLOAT_EQ(0.f, box.min[0]);
  EXPECT_FLOAT_EQ(-1.f, box.min[1]);
  EXPECT_FLOAT_EQ(0.f, box.min[2]);
  EXPECT_FLOAT_EQ(3.f, box.max[0]);
  EXPECT_FLOAT_EQ(1.f, box.max[1]);
  EXPECT_FLOAT_EQ(4.f, box.max[2]);

  BoundingBox with_empty = unit_box();
  with_empty.merge(BoundingBox());   // eine leere Box aendert nichts
  EXPECT_FLOAT_EQ(1.f, with_empty.max[0]);
  EXPECT_FLOAT_EQ(0.f, with_empty.min[2]);
}

TEST(BOUNDING_BOX, CenterExtentAndLongestAxis) {
  BoundingBox box({0.f, 0.f, 0.f}, {2.f, 6.f, 4.f});
  EXPECT_FLOAT_EQ(1.f, box.center()[0]);
  EXPECT_FLOAT_EQ(3.f, box.center()[1]);
  EXPECT_FLOAT_EQ(6.f, box.extent()[1]);
  EXPECT_EQ(1, box.longest_axis());
  EXPECT_EQ(0, unit_box().longest_axis());   // bei Gleichstand die erste Achse
}

TEST(BOUNDING_BOX, SurfaceArea) {
  EXPECT_FLOAT_EQ(6.f, unit_box().surface_area());
  EXPECT_FLOAT_EQ(2.f * (2.f * 3.f + 3.f * 4.f + 4.f * 2.f), BoundingBox({0.f, 0.f, 0.f}, {2.f, 3.f, 4.f}).surface_area());
  EXPECT_FLOAT_EQ(2.f * 6.f, BoundingBox({0.f, 0.f, 0.f}, {2.f, 3.f, 0.f}).surface_area());   // flache Box: Vorder- und Rueckseite
}

TEST(BOUNDING_BOX, ContainsIncludesTheSides) {
  EXPECT_TRUE( unit_box().contains({0.5f, 0.5f, 0.5f}) );
  EXPECT_TRUE( unit_box().contains({0.f, 1.f, 0.f}) );
  EXPECT_FALSE( unit_box().contains({1.01f, 0.5f, 0.5f}) );
  EXPECT_FALSE( unit_box().contains({0.5f, -0.01f, 0.5f}) );
}

// ---------------------------------------------------------------- Slab-Test

TEST(BOUNDING_BOX_SLAB, HitsFromOutside) {
  float t = -1.f;
  ASSERT_TRUE( unit_box().intersects(Ray3df{{0.5f, 0.5f, -2.f}, {0.f, 0.f, 1.f}}, inf(), t) );
  EXPECT_NEAR(2.f, t, 0.00001);
}

TEST(BOUNDING_BOX_SLAB, DirectionNeedsNoUnitLength) {
  float t = -1.f;
  ASSERT_TRUE( unit_box().intersects(Ray3df{{0.5f, 0.5f, -2.f}, {0.f, 0.f, 4.f}}, inf(), t) );
  EXPECT_NEAR(0.5f, t, 0.00001);   // t gilt fuer die gegebene Richtung
}

TEST(BOUNDING_BOX_SLAB, MissesBesideTheBox) {
  float t;
  EXPECT_FALSE( unit_box().intersects(Ray3df{{1.5f, 0.5f, -2.f}, {0.f, 0.f, 1.f}}, inf(), t) );
  EXPECT_FALSE( unit_box().intersects(Ray3df{{0.5f, 2.f, -2.f}, {0.f, 0.f, 1.f}}, inf(), t) );
}

TEST(BOUNDING_BOX_SLAB, MissesBoxBehindTheRay) {
  float t;
  EXPECT_FALSE( unit_box().intersects(Ray3df{{0.5f, 0.5f, 3.f}, {0.f, 0.f, 1.f}}, inf(), t) );
}

TEST(BOUNDING_BOX_SLAB, OriginInsideTheBoxEntersAtZero) {
  float t = -1.f;
  ASSERT_TRUE( unit_box().intersects(Ray3df{{0.5f, 0.5f, 0.5f}, {1.f, 2.f, 3.f}}, inf(), t) );
  EXPECT_FLOAT_EQ(0.f, t);
}

TEST(BOUNDING_BOX_SLAB, DiagonalRayHitsAndMissesCorner) {
  float t;
  EXPECT_TRUE( unit_box().intersects(Ray3df{{-1.f, -1.f, -1.f}, {1.f, 1.f, 1.f}}, inf(), t) );   // genau durch die Ecken
  EXPECT_FALSE( unit_box().intersects(Ray3df{{-1.f, 0.f, 3.2f}, {1.f, 0.f, -1.f}}, inf(), t) );  // x-Intervall [1, 2], z-Intervall [2.2, 3.2]: knapp vorbei
}

TEST(BOUNDING_BOX_SLAB, ParallelRayInsideOrOutsideOfTheSlab) {
  float t;
  EXPECT_TRUE( unit_box().intersects(Ray3df{{-1.f, 0.5f, 0.5f}, {1.f, 0.f, 0.f}}, inf(), t) );   // y und z sind 0 und liegen dazwischen
  EXPECT_FALSE( unit_box().intersects(Ray3df{{-1.f, 1.5f, 0.5f}, {1.f, 0.f, 0.f}}, inf(), t) );  // y ausserhalb
  EXPECT_FALSE( unit_box().intersects(Ray3df{{-1.f, 0.5f, -0.5f}, {1.f, 0.f, 0.f}}, inf(), t) ); // z ausserhalb
}

TEST(BOUNDING_BOX_SLAB, RayAlongTheSideCountsAsHit) {
  float t;
  EXPECT_TRUE( unit_box().intersects(Ray3df{{-1.f, 1.f, 0.5f}, {1.f, 0.f, 0.f}}, inf(), t) );   // liegt genau in der Seite y = 1
  EXPECT_TRUE( unit_box().intersects(Ray3df{{1.f, 0.5f, 0.5f}, {0.f, 1.f, 0.f}}, inf(), t) );   // startet genau auf der Seite x = 1
}

TEST(BOUNDING_BOX_SLAB, MaximumDistanceLimitsTheSearch) {
  float t;
  Ray3df ray = {{0.5f, 0.5f, -2.f}, {0.f, 0.f, 1.f}};   // die Box beginnt bei t = 2
  EXPECT_TRUE( unit_box().intersects(ray, 2.5f, t) );
  EXPECT_FALSE( unit_box().intersects(ray, 1.5f, t) );
}

TEST(BOUNDING_BOX_SLAB, FlatBoxIsHitInItsPlane) {
  BoundingBox flat({-1.f, 0.f, -1.f}, {1.f, 0.f, 1.f});   // z.B. die Platte der Testszene
  float t = -1.f;
  ASSERT_TRUE( flat.intersects(Ray3df{{0.f, 5.f, 0.f}, {0.f, -1.f, 0.f}}, inf(), t) );
  EXPECT_NEAR(5.f, t, 0.00001);
  EXPECT_FALSE( flat.intersects(Ray3df{{3.f, 5.f, 0.f}, {0.f, -1.f, 0.f}}, inf(), t) );
  EXPECT_TRUE( flat.intersects(Ray3df{{-3.f, 0.f, 0.f}, {1.f, 0.f, 0.f}}, inf(), t) );   // Strahl in der Ebene der flachen Box
}

// Die Variante mit Kehrwert der Richtung muss dasselbe liefern wie die mit Division, auch bei Richtungen mit Nullen
TEST(BOUNDING_BOX_SLAB, InverseDirectionVariantGivesTheSameResult) {
  BoundingBox box({-1.f, 0.5f, -2.f}, {2.f, 3.f, 1.f});
  int checked = 0, hits = 0;
  for (int i = 0; i < 4000; ++i) {
    // Richtungskomponenten aus {-1, 0, 1, 2.5}, Ursprung auf einem Raster, das auch Punkte genau auf den Seiten enthaelt
    const float components[4] = {-1.f, 0.f, 1.f, 2.5f};
    Vector3df direction = {components[i % 4], components[(i / 4) % 4], components[(i / 16) % 4]};
    if (direction[0] == 0.f && direction[1] == 0.f && direction[2] == 0.f)
      continue;
    Vector3df origin = {-3.f + 0.5f * float(i % 13), -1.f + 0.5f * float((i / 13) % 11), -4.f + 0.5f * float((i / 143) % 13)};
    Ray3df ray = {origin, direction};

    float t_division = -1.f, t_inverse = -1.f;
    bool by_division = box.intersects(ray, inf(), t_division);
    Vector3df inverse = {1.f / direction[0], 1.f / direction[1], 1.f / direction[2]};
    bool by_inverse = box.intersects(origin, inverse, inf(), t_inverse);

    EXPECT_EQ(by_division, by_inverse) << i;
    if (by_division) {
      EXPECT_FLOAT_EQ(t_division, t_inverse) << i;
      ++hits;
    }
    ++checked;
  }
  EXPECT_GT(checked, 3000);
  EXPECT_GT(hits, 300);   // sowohl Treffer als auch Fehlschuesse werden verglichen
  EXPECT_LT(hits, checked - 300);
}

TEST(BOUNDING_BOX_SLAB, EmptyBoxIsNeverHit) {
  float t;
  EXPECT_FALSE( BoundingBox().intersects(Ray3df{{0.f, 0.f, 0.f}, {1.f, 1.f, 1.f}}, inf(), t) );
  EXPECT_FALSE( BoundingBox().intersects(Ray3df{{0.f, 0.f, 0.f}, {-1.f, 0.f, 0.f}}, inf(), t) );
}

// Der Rundungszuschlag darf einen Treffer genau auf einer Seite nicht verlieren: ein Strahl, der die Box
// in einem Punkt der Seite beruehrt, den die Division knapp verfehlt.
TEST(BOUNDING_BOX_SLAB, GrazingHitsAreNotLostByRounding) {
  BoundingBox box({0.1f, 0.1f, 0.1f}, {0.7f, 0.7f, 0.7f});
  int missed = 0;
  for (int i = 0; i < 2000; ++i) {
    // Strahl, der durch die Ecke (0.7, 0.7, 0.7) laeuft
    Vector3df origin = {1.f + 0.01f * float(i % 37), 1.f + 0.013f * float(i % 29), 1.f + 0.017f * float(i % 23)};
    Vector3df direction = Vector3df{0.7f, 0.7f, 0.7f} - origin;
    float t;
    if (!box.intersects(Ray3df{origin, direction}, inf(), t))
      ++missed;
  }
  EXPECT_EQ(0, missed);
}


// Eine Richtungskomponente -0 muss sich wie +0 verhalten: der Strahl liegt genau auf einer Seite der Box
TEST(BOUNDING_BOX_SLAB, NegativeZeroDirectionOnTheSideCountsAsHit) {
  BoundingBox box({0.f, 0.f, 0.f}, {1.f, 1.f, 1.f});
  float t;
  for (float x : {0.f, 1.f}) {   // auf der kleinsten und der groessten Seite in x
    for (float zero : {0.f, -0.f}) {
      Ray3df ray = {{x, 0.5f, 2.f}, {zero, 0.f, -1.f}};
      EXPECT_TRUE( box.intersects(ray, inf(), t) ) << "x " << x << ", Richtung " << zero;
      EXPECT_TRUE( box.intersects(ray.origin, inverse_direction(ray.direction), inf(), t) ) << "x " << x << ", Richtung " << zero;
    }
  }
}

}
