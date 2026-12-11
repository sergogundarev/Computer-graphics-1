#version 450

layout(location = 0) in vec3 fragNormal;
layout(location = 1) in vec3 fragColor;
layout(location = 2) in vec3 fragWorldPos;

layout(location = 0) out vec4 outColor;

// Позиция источника света и цвет — зададим в мировых координатах.
const vec3 lightPos = vec3(-3.0, 5.0, 2.0);
const vec3 lightColor = vec3(1.0, 1.0, 1.0);
const vec3 ambientColor = vec3(0.15, 0.15, 0.18);

void main() {
    // Нормаль после интерполяции может потерять длину — нормализуем.
    vec3 N = normalize(fragNormal);

    // Направление от фрагмента к источнику света.
    vec3 L = normalize(lightPos - fragWorldPos);

    // Ламбертово освещение: максимум(0, N·L).
    float diff = max(dot(N, L), 0.0);

    // Итоговый цвет: ambient + diffuse.
    vec3 color = ambientColor * fragColor + lightColor * diff * fragColor;

    outColor = vec4(color, 1.0);
}