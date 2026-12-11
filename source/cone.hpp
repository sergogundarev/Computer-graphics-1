#pragma once

#include <cstdint>
#include <vector>

#include "math.hpp"

namespace geometry {

// Описание одной вершины. Должно совпадать с vertex input в пайплайне
// и с layout(location = ...) в шейдере.
struct Vertex {
    math::Vec3 position;
    math::Vec3 normal;
    math::Vec3 color;
};

// Меш — то, что мы загружаем в GPU.
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

// Генерирует конус с заданным радиусом основания, высотой и числом
// сегментов вокруг оси. Ось конуса — Y. Основание лежит в плоскости y = -height/2,
// вершина — в точке (0, +height/2, 0). Конус стоит «вершиной вверх».
//
// Вершины боковой поверхности дублируются: у основания и у вершины
// разные нормали, поэтому одна вершина не может использоваться и там, и там.
Mesh createCone(float radius, float height, uint32_t segments);

} // namespace geometry