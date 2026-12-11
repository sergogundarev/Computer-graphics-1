#version 450

// Входные данные: то, что мы задаём в vertex buffer.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;

// Uniform-буфер: матрицы и параметры, которые обновляются каждый кадр.
// set = 0, binding = 0 — привязка, которую мы укажем в дескриптор-сете.
layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 model;       // модель → мир
    mat4 view;        // мир → камера
    mat4 proj;        // камера → clip space
    vec3 cameraPos;   // позиция камеры в мировых координатах (для расчёта отражённого света)
    float _pad0;      // выравнивание до 16 байт (std140 layout требует padding)
} ubo;

// Выходные данные: передаются в fragment shader.
layout(location = 0) out vec3 fragNormal;
layout(location = 1) out vec3 fragColor;
layout(location = 2) out vec3 fragWorldPos;

void main() {
    // Переводим позицию в мировые координаты.
    vec4 worldPos = ubo.model * vec4(inPosition, 1.0);

    // Нормали нужно трансформировать матрицей нормалей.
    // Для uniform-масштабирования достаточно mat3(model), но для общего случая
    // используется transpose(inverse(mat3(model))). Здесь модель масштабируется
    // равномерно, так что mat3 достаточно.
    vec3 worldNormal = normalize(mat3(ubo.model) * inNormal);

    // Итоговая позиция: world → view → clip.
    gl_Position = ubo.proj * ubo.view * worldPos;

    fragNormal = worldNormal;
    fragColor = inColor;
    fragWorldPos = worldPos.xyz;
}