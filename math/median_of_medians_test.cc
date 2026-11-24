#include "median_of_medians.h"
#include "gtest/gtest.h"
#include <cstdlib>
#include <vector>

namespace {

// prueft die Zusicherung der Auswahl: an nth steht das Element der sortierten Folge, davor nichts Groesseres, danach nichts Kleineres
void expect_selected(std::vector<int> values, size_t nth) {
  std::vector<int> sorted = values;
  std::sort(sorted.begin(), sorted.end());

  nth_element_median_of_medians(values.begin(), values.begin() + nth, values.end());

  EXPECT_EQ(sorted[nth], values[nth]) << "size " << values.size() << ", nth " << nth;
  for (size_t i = 0; i < nth; ++i)
    EXPECT_LE(values[i], values[nth]);
  for (size_t i = nth + 1; i < values.size(); ++i)
    EXPECT_GE(values[i], values[nth]);

  std::vector<int> after = values;   // es darf nichts verloren gehen
  std::sort(after.begin(), after.end());
  EXPECT_EQ(sorted, after);
}

TEST(MEDIAN_OF_MEDIANS, SingleElement) {
  expect_selected({42}, 0);
}

TEST(MEDIAN_OF_MEDIANS, SmallRangesUseSorting) {
  expect_selected({5, 3, 4, 1, 2}, 2);
  expect_selected({2, 1}, 0);
  expect_selected({2, 1}, 1);
}

TEST(MEDIAN_OF_MEDIANS, EveryPositionOfRandomRange) {
  std::vector<int> values;
  for (int i = 0; i < 123; ++i)
    values.push_back(rand() % 1000);
  for (size_t nth = 0; nth < values.size(); ++nth)
    expect_selected(values, nth);
}

TEST(MEDIAN_OF_MEDIANS, MedianOfRandomRangesOfManySizes) {
  for (size_t size = 1; size <= 600; size += 7) {
    std::vector<int> values;
    for (size_t i = 0; i < size; ++i)
      values.push_back(rand() % 10000 - 5000);
    expect_selected(values, size / 2);
  }
}

// viele gleiche Werte sind der Fall, in dem eine Partition in nur zwei Bereiche nicht schrumpft
TEST(MEDIAN_OF_MEDIANS, ManyEqualValues) {
  std::vector<int> values;
  for (int i = 0; i < 500; ++i)
    values.push_back(i % 3);
  expect_selected(values, 250);

  expect_selected(std::vector<int>(300, 7), 150);
}

TEST(MEDIAN_OF_MEDIANS, SortedAndReversedInput) {
  std::vector<int> up, down;
  for (int i = 0; i < 400; ++i) {
    up.push_back(i);
    down.push_back(400 - i);
  }
  expect_selected(up, 200);
  expect_selected(down, 200);
}

TEST(MEDIAN_OF_MEDIANS, WorksWithComparatorOnFloats) {
  std::vector<float> values = {3.5f, -1.f, 8.25f, 0.f, 2.f, 9.f, -4.f, 7.f, 1.f, 6.f};
  nth_element_median_of_medians(values.begin(), values.begin() + 3, values.end(), std::greater<float>());
  EXPECT_FLOAT_EQ(6.f, values[3]);   // absteigend sortiert: 9, 8.25, 7, 6, ...
}

}
