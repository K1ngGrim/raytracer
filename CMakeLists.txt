cmake_minimum_required (VERSION 3.10)
project (raytracer)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-g -Wall -Wextra -Wpedantic)

find_package(GTest)

# math: Vektoren und Farben, geometry: Strahl, Kugel, Dreieck, scene: Objekte, Materialien, Licht und Suchen,
# render: Kamera, Beleuchtung und Schleife ueber die Pixel, io: Wavefront-Import und BMP-Ausgabe
set(MATH_SOURCES math/math.cc math/color.cc)
set(SCENE_SOURCES ${MATH_SOURCES} geometry/geometry.cc geometry/bounding_box.cc scene/material.cc scene/scene_object.cc scene/kd_tree.cc scene/scene.cc)
set(RENDER_SOURCES ${SCENE_SOURCES} render/camera.cc render/shader.cc render/renderer.cc)

# Unit-Tests mit GoogleTest, nur wenn GoogleTest installiert ist. Ausfuehren mit ctest im Build-Verzeichnis
if(GTest_FOUND)
    enable_testing()
    add_executable(math_test math/math_test.cc ${MATH_SOURCES})
    target_link_libraries(math_test GTest::gtest GTest::gtest_main)

    add_executable(geometry_test geometry/geometry_test.cc math/math.cc geometry/geometry.cc)
    target_link_libraries(geometry_test GTest::gtest GTest::gtest_main)

    add_executable(median_of_medians_test math/median_of_medians_test.cc)
    target_link_libraries(median_of_medians_test GTest::gtest GTest::gtest_main)

    add_executable(bounding_box_test geometry/bounding_box_test.cc geometry/bounding_box.cc geometry/geometry.cc math/math.cc)
    target_link_libraries(bounding_box_test GTest::gtest GTest::gtest_main)

    add_executable(kd_tree_test scene/kd_tree_test.cc ${SCENE_SOURCES})
    target_link_libraries(kd_tree_test GTest::gtest GTest::gtest_main)

    add_executable(scene_test scene/scene_test.cc ${SCENE_SOURCES})
    target_link_libraries(scene_test GTest::gtest GTest::gtest_main)

    add_executable(render_test render/render_test.cc ${RENDER_SOURCES})
    target_link_libraries(render_test GTest::gtest GTest::gtest_main)

    add_executable(obj_loader_test io/obj_loader_test.cc io/obj_loader.cc ${SCENE_SOURCES})
    target_link_libraries(obj_loader_test GTest::gtest GTest::gtest_main)

    add_executable(bmp_test io/bmp_test.cc io/bmp.cc ${MATH_SOURCES})
    target_link_libraries(bmp_test GTest::gtest GTest::gtest_main)

    add_test(NAME math_test COMMAND math_test)
    add_test(NAME geometry_test COMMAND geometry_test)
    add_test(NAME median_of_medians_test COMMAND median_of_medians_test)
    add_test(NAME bounding_box_test COMMAND bounding_box_test)
    add_test(NAME kd_tree_test COMMAND kd_tree_test)
    add_test(NAME scene_test COMMAND scene_test)
    add_test(NAME render_test COMMAND render_test)
    add_test(NAME obj_loader_test COMMAND obj_loader_test)
    add_test(NAME bmp_test COMMAND bmp_test)
endif()

add_executable(raytracer raytracer.cc io/obj_loader.cc io/bmp.cc ${RENDER_SOURCES})

# Auswertung des k-d-Baums fuer den Bericht (bericht/messung)
add_executable(baumstatistik bericht/messung/baumstatistik.cc io/obj_loader.cc ${RENDER_SOURCES})
