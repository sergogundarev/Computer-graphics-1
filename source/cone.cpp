#include "cone.hpp"

namespace geometry {

Mesh createCone(float radius, float height, uint32_t segments) {
    Mesh mesh;

    const float halfHeight = height * 0.5f;
    const float apexY = halfHeight;      // вершина сверху
    const float baseY = -halfHeight;     // основание снизу

    // Цвет конуса: боковая поверхность — синеватая, основание — серое.
    // Так нагляднее видно, что происходит с освещением.
    const math::Vec3 sideColor   = {0.4f, 0.6f, 0.95f};
    const math::Vec3 baseColor   = {0.6f, 0.6f, 0.65f};

    // Шаг угла между соседними сегментами.
    const float step = 2.0f * math::PI / static_cast<float>(segments);

    // ---------- Боковая поверхность ----------
    // Для каждого сегмента создаём два треугольника:
    //   (вершина, низ_i, низ_{i+1})
    // При этом для основания и вершины генерируем отдельные вершины,
    // потому что нормали у них разные: у вершины нормаль наклонена
    // вдоль образующей, у основания — тоже, но с другим наклоном.

    // Наклонная высота (slant height) — длина образующей от основания до вершины.
    // Нужна для правильной нормали боковой поверхности.
    const float slant = std::sqrt(radius * radius + height * height);

    // Нормаль боковой поверхности в точке основания:
    // она перпендикулярна образующей. Направление (cos, sin) по окружности,
    // плюс компонента вдоль оси Y.
    // Формула: normal = (cos*height/slant, radius/slant, sin*height/slant).
    // Знак Y положительный — нормаль смотрит «вверх и наружу».

    for (uint32_t i = 0; i < segments; ++i) {
        float a0 = step * static_cast<float>(i);
        float a1 = step * static_cast<float>(i + 1);

        // Точки на окружности основания.
        math::Vec3 p0 = {radius * std::cos(a0), baseY, radius * std::sin(a0)};
        math::Vec3 p1 = {radius * std::cos(a1), baseY, radius * std::sin(a1)};

        // Нормали в этих точках.
        math::Vec3 n0 = math::normalize(
            {std::cos(a0) * height / slant, radius / slant, std::sin(a0) * height / slant});
        math::Vec3 n1 = math::normalize(
            {std::cos(a1) * height / slant, radius / slant, std::sin(a1) * height / slant});

        // Вершина конуса. Нормаль в вершине — среднее между n0 и n1,
        // чтобы получилось плавное затенение вдоль ребра.
        math::Vec3 apex = {0.0f, apexY, 0.0f};
        math::Vec3 nApex = math::normalize(n0 + n1);

        // Индексы вершин, которые сейчас добавим.
        uint32_t baseIndex = static_cast<uint32_t>(mesh.vertices.size());

        mesh.vertices.push_back({apex, nApex, sideColor}); // 0
        mesh.vertices.push_back({p0,   n0,     sideColor}); // 1
        mesh.vertices.push_back({p1,   n1,     sideColor}); // 2

        mesh.indices.push_back(baseIndex + 0);
        mesh.indices.push_back(baseIndex + 1);
        mesh.indices.push_back(baseIndex + 2);
    }

    // ---------- Основание ----------
    // Основание — это веер из треугольников с центром в (0, baseY, 0).
    // Нормаль основания — (0, -1, 0), потому что основание смотрит вниз.

    math::Vec3 baseCenter = {0.0f, baseY, 0.0f};
    math::Vec3 baseNormal = {0.0f, -1.0f, 0.0f};

    uint32_t baseCenterIndex = static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({baseCenter, baseNormal, baseColor});

    // Сначала добавим все точки по окружности основания.
    uint32_t ringStartIndex = static_cast<uint32_t>(mesh.vertices.size());
    for (uint32_t i = 0; i < segments; ++i) {
        float a = step * static_cast<float>(i);
        math::Vec3 p = {radius * std::cos(a), baseY, radius * std::sin(a)};
        mesh.vertices.push_back({p, baseNormal, baseColor});
    }

    // Теперь индексы: треугольники (центр, ring[i], ring[i+1]).
    // Порядок обхода — по часовой, если смотреть снизу, чтобы нормаль
    // совпала с baseNormal.
    for (uint32_t i = 0; i < segments; ++i) {
        uint32_t i0 = ringStartIndex + i;
        uint32_t i1 = ringStartIndex + ((i + 1) % segments);

        mesh.indices.push_back(baseCenterIndex);
        mesh.indices.push_back(i1);
        mesh.indices.push_back(i0);
    }

    return mesh;
}

} // namespace geometry