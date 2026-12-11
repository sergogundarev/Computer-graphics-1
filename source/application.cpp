#include "application.hpp"

#include <imgui.h>

#include <cstring>
#include <iostream>

#include "cone.hpp"
#include "math.hpp"

namespace application {

namespace {

// ---------------------------------------------------------------------------
// Состояние сцены: всё, что можно менять из ImGui.
// ---------------------------------------------------------------------------
struct AppState {
    bool usePerspective = true;     // true = перспектива, false = ортография

    float yaw = 0.0f;               // поворот вокруг Y (градусы)
    float pitch = 0.0f;             // поворот вокруг X
    float roll = 0.0f;              // поворот вокруг Z

    float scale = 1.0f;             // равномерный масштаб
    float offsetX = 0.0f;           // перенос по X
    float offsetY = 0.0f;
    float offsetZ = 0.0f;

    float fovDegrees = 60.0f;       // вертикальный FOV для перспективы
    float orthoHeight = 2.5f;       // «полувысота» ортопроекции

    float cameraDistance = 4.0f;    // расстояние камеры от начала координат

    bool autoRotate = false;        // автоматическое вращение по Y
    float autoRotateSpeed = 60.0f;  // градусов в секунду
};

AppState state;

// ---------------------------------------------------------------------------
// Vulkan-ресурсы, принадлежащие сцене.
// ---------------------------------------------------------------------------
struct SceneResources {
    geometry::Mesh mesh;

    graphics::internal::Buffer vertexBuffer;
    graphics::internal::Buffer indexBuffer;
    graphics::internal::Buffer uniformBuffer;

    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;

    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;

    uint32_t indexCount = 0;

    // Униформа, которую отправляем в шейдер. Раскладка должна совпадать
    // с layout(set = 0, binding = 0) в cone.vert.
    struct UniformData {
        math::Mat4 model;
        math::Mat4 view;
        math::Mat4 proj;
        math::Vec3 cameraPos;
        float _pad0;                // padding до 16 байт — требование std140
    } uniform;
};

SceneResources scene;

// ---------------------------------------------------------------------------
// Загрузка шейдеров и создание графического пайплайна.
// ---------------------------------------------------------------------------
bool createPipeline() {
    using namespace graphics::internal;

    const std::string shadersDir = getShadersDir();
    const std::string vertPath = shadersDir + "/cone.vert.spv";
    const std::string fragPath = shadersDir + "/cone.frag.spv";

    VkShaderModule vertModule = loadShaderModule(vertPath);
    VkShaderModule fragModule = loadShaderModule(fragPath);
    if (vertModule == VK_NULL_HANDLE || fragModule == VK_NULL_HANDLE) {
        std::cerr << "Failed to load shaders from " << shadersDir << '\n';
        return false;
    }

    // Стадии пайплайна.
    const VkPipelineShaderStageCreateInfo shaderStages[] = {
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = vertModule,
            .pName = "main",
        },
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = fragModule,
            .pName = "main",
        },
    };

    // Vertex input: три vec3 — position, normal, color.
    // Смещения и stride должны совпадать с layout в geometry::Vertex.
    const VkVertexInputBindingDescription binding = {
        .binding = 0,
        .stride = sizeof(geometry::Vertex),
        .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
    };

    const VkVertexInputAttributeDescription attributes[] = {
        { .location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
          .offset = offsetof(geometry::Vertex, position) },
        { .location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
          .offset = offsetof(geometry::Vertex, normal) },
        { .location = 2, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
          .offset = offsetof(geometry::Vertex, color) },
    };

    const VkPipelineVertexInputStateCreateInfo vertexInput = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &binding,
        .vertexAttributeDescriptionCount = 3,
        .pVertexAttributeDescriptions = attributes,
    };

    const VkPipelineInputAssemblyStateCreateInfo inputAssembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        .primitiveRestartEnable = VK_FALSE,
    };

    // Viewport и scissor — динамические, чтобы не пересоздавать пайплайн
    // при изменении размера окна.
    const VkPipelineViewportStateCreateInfo viewportState = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1,
    };

    const VkPipelineRasterizationStateCreateInfo rasterizer = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .depthClampEnable = VK_FALSE,
        .rasterizerDiscardEnable = VK_FALSE,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_BACK_BIT,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .depthBiasEnable = VK_FALSE,
        .lineWidth = 1.0f,
    };

    const VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
        .sampleShadingEnable = VK_FALSE,
    };

    const VkPipelineDepthStencilStateCreateInfo depthStencil = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        .depthTestEnable = VK_TRUE,
        .depthWriteEnable = VK_TRUE,
        .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL,
        .depthBoundsTestEnable = VK_FALSE,
        .stencilTestEnable = VK_FALSE,
    };

    const VkPipelineColorBlendAttachmentState colorAttachment = {
        .blendEnable = VK_FALSE,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };

    const VkPipelineColorBlendStateCreateInfo colorBlend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .logicOpEnable = VK_FALSE,
        .attachmentCount = 1,
        .pAttachments = &colorAttachment,
    };

    const VkDynamicState dynamicStates[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
    };

    const VkPipelineDynamicStateCreateInfo dynamicState = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates = dynamicStates,
    };

    const VkPipelineLayoutCreateInfo pipelineLayout = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &scene.descriptorSetLayout,
    };

    if (vkCreatePipelineLayout(getDevice(), &pipelineLayout, nullptr,
                               &scene.pipelineLayout) != VK_SUCCESS) {
        std::cerr << "Failed to create pipeline layout\n";
        return false;
    }

    const VkGraphicsPipelineCreateInfo pipelineInfo = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2,
        .pStages = shaderStages,
        .pVertexInputState = &vertexInput,
        .pInputAssemblyState = &inputAssembly,
        .pViewportState = &viewportState,
        .pRasterizationState = &rasterizer,
        .pMultisampleState = &multisample,
        .pDepthStencilState = &depthStencil,
        .pColorBlendState = &colorBlend,
        .pDynamicState = &dynamicState,
        .layout = scene.pipelineLayout,
        .renderPass = getRenderPass(),
        .subpass = 0,
    };

    if (vkCreateGraphicsPipelines(getDevice(), VK_NULL_HANDLE, 1, &pipelineInfo,
                                  nullptr, &scene.pipeline) != VK_SUCCESS) {
        std::cerr << "Failed to create graphics pipeline\n";
        return false;
    }

    // Шейдерные модули больше не нужны после создания пайплайна.
    vkDestroyShaderModule(getDevice(), vertModule, nullptr);
    vkDestroyShaderModule(getDevice(), fragModule, nullptr);

    return true;
}

// ---------------------------------------------------------------------------
// Дескриптор-сет layout: один uniform-буфер на binding 0.
// ---------------------------------------------------------------------------
bool createDescriptorSetLayout() {
    using namespace graphics::internal;

    const VkDescriptorSetLayoutBinding binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
    };

    const VkDescriptorSetLayoutCreateInfo layoutInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &binding,
    };

    if (vkCreateDescriptorSetLayout(getDevice(), &layoutInfo, nullptr,
                                    &scene.descriptorSetLayout) != VK_SUCCESS) {
        std::cerr << "Failed to create descriptor set layout\n";
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Пул и сам дескриптор-сет, куда привязываем uniform-буфер.
// ---------------------------------------------------------------------------
bool createDescriptorSet() {
    using namespace graphics::internal;

    const VkDescriptorPoolSize poolSize = {
        .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
    };

    const VkDescriptorPoolCreateInfo poolInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &poolSize,
    };

    if (vkCreateDescriptorPool(getDevice(), &poolInfo, nullptr,
                               &scene.descriptorPool) != VK_SUCCESS) {
        std::cerr << "Failed to create descriptor pool\n";
        return false;
    }

    const VkDescriptorSetAllocateInfo allocInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = scene.descriptorPool,
        .descriptorSetCount = 1,
        .pSetLayouts = &scene.descriptorSetLayout,
    };

    if (vkAllocateDescriptorSets(getDevice(), &allocInfo,
                                 &scene.descriptorSet) != VK_SUCCESS) {
        std::cerr << "Failed to allocate descriptor set\n";
        return false;
    }

    // Привязываем uniform-буфер к дескриптор-сету.
    const VkDescriptorBufferInfo bufferInfo = {
        .buffer = scene.uniformBuffer.buffer,
        .offset = 0,
        .range = sizeof(SceneResources::UniformData),
    };

    const VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = scene.descriptorSet,
        .dstBinding = 0,
        .dstArrayElement = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .pBufferInfo = &bufferInfo,
    };

    vkUpdateDescriptorSets(getDevice(), 1, &write, 0, nullptr);
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Публичные функции
// ---------------------------------------------------------------------------

bool initialize() {
    using namespace graphics::internal;

    // 1. Геометрия конуса. Радиус 1, высота 2, 50 сегментов вокруг оси.
    scene.mesh = geometry::createCone(1.0f, 2.0f, 50);
    scene.indexCount = static_cast<uint32_t>(scene.mesh.indices.size());

    // 2. Vertex buffer (device-local, наполняется через staging).
    const VkDeviceSize vbSize = sizeof(geometry::Vertex) * scene.mesh.vertices.size();
    scene.vertexBuffer = createBuffer(
        vbSize,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VMA_MEMORY_USAGE_AUTO,
        0);
    if (scene.vertexBuffer.buffer == VK_NULL_HANDLE) return false;
    uploadToBuffer(scene.vertexBuffer, scene.mesh.vertices.data(), vbSize);

    // 3. Index buffer (device-local).
    const VkDeviceSize ibSize = sizeof(uint32_t) * scene.mesh.indices.size();
    scene.indexBuffer = createBuffer(
        ibSize,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
        VMA_MEMORY_USAGE_AUTO,
        0);
    if (scene.indexBuffer.buffer == VK_NULL_HANDLE) return false;
    uploadToBuffer(scene.indexBuffer, scene.mesh.indices.data(), ibSize);

    // 4. Uniform buffer (host-visible, обновляется каждый кадр).
    scene.uniformBuffer = createBuffer(
        sizeof(SceneResources::UniformData),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
            VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (scene.uniformBuffer.buffer == VK_NULL_HANDLE) return false;

    // 5. Дескриптор-сет.
    if (!createDescriptorSetLayout()) return false;
    if (!createDescriptorSet()) return false;

    // 6. Пайплайн.
    if (!createPipeline()) return false;

    return true;
}

void shutdown() {
    using namespace graphics::internal;

    // Ждём завершения всех операций на GPU, прежде чем разрушать ресурсы.
    vkDeviceWaitIdle(getDevice());

    if (scene.pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(getDevice(), scene.pipeline, nullptr);
    }
    if (scene.pipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(getDevice(), scene.pipelineLayout, nullptr);
    }
    if (scene.descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(getDevice(), scene.descriptorPool, nullptr);
    }
    if (scene.descriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(getDevice(), scene.descriptorSetLayout, nullptr);
    }

    destroyBuffer(scene.uniformBuffer);
    destroyBuffer(scene.indexBuffer);
    destroyBuffer(scene.vertexBuffer);
}

void update([[maybe_unused]] double time) {
    ImGui::Begin("Controls");

    ImGui::Text("Projection");
    ImGui::RadioButton("Perspective", reinterpret_cast<int*>(&state.usePerspective), 1);
    ImGui::SameLine();
    ImGui::RadioButton("Orthographic", reinterpret_cast<int*>(&state.usePerspective), 0);

    ImGui::Separator();
    ImGui::Text("Transformations");
    ImGui::SliderFloat("Yaw",   &state.yaw,   -180.0f, 180.0f);
    ImGui::SliderFloat("Pitch", &state.pitch, -180.0f, 180.0f);
    ImGui::SliderFloat("Roll",  &state.roll,  -180.0f, 180.0f);
    ImGui::SliderFloat("Scale", &state.scale, 0.1f, 5.0f);

    ImGui::Separator();
    ImGui::Text("Position");
    ImGui::SliderFloat("X", &state.offsetX, -5.0f, 5.0f);
    ImGui::SliderFloat("Y", &state.offsetY, -5.0f, 5.0f);
    ImGui::SliderFloat("Z", &state.offsetZ, -5.0f, 5.0f);

    ImGui::Separator();
    ImGui::Text("Projection parameters");
    ImGui::SliderFloat("FOV (deg)", &state.fovDegrees, 10.0f, 120.0f);
    ImGui::SliderFloat("Ortho height", &state.orthoHeight, 0.5f, 10.0f);
    ImGui::SliderFloat("Camera distance", &state.cameraDistance, 1.0f, 20.0f);

    ImGui::Separator();
    ImGui::Checkbox("Auto rotate", &state.autoRotate);
    ImGui::SliderFloat("Auto rotate speed", &state.autoRotateSpeed, 0.0f, 360.0f);

    ImGui::End();

    // Автовращение: крутим по Y со заданной скоростью.
    if (state.autoRotate) {
        state.yaw += state.autoRotateSpeed * static_cast<float>(time);
        if (state.yaw > 180.0f) state.yaw -= 360.0f;
        if (state.yaw < -180.0f) state.yaw += 360.0f;
    }
}

void render(const graphics::internal::FrameData& fd) {
    using namespace graphics::internal;

    // -------------------------------------------------------------------------
    // 1. Пересчитываем матрицы из текущего состояния.
    // -------------------------------------------------------------------------
    const VkExtent2D extent = getSwapchainExtent();
    const float aspect = static_cast<float>(extent.width) /
                         static_cast<float>(extent.height);

    // Модель: масштаб → повороты → перенос.
    // Порядок применения: сначала масштаб, потом поворот, потом перенос.
    math::Mat4 model = math::Mat4::identity();
    model = math::Mat4::multiply(math::Mat4::translate({state.offsetX, state.offsetY, state.offsetZ}), model);
    model = math::Mat4::multiply(math::Mat4::rotateY(math::radians(state.yaw)), model);
    model = math::Mat4::multiply(math::Mat4::rotateX(math::radians(state.pitch)), model);
    model = math::Mat4::multiply(math::Mat4::rotateZ(math::radians(state.roll)), model);
    model = math::Mat4::multiply(math::Mat4::scale({state.scale, state.scale, state.scale}), model);

    // Камера: смотрим с положительного Z на начало координат.
    const math::Vec3 eye = {0.0f, 0.0f, state.cameraDistance};
    const math::Vec3 center = {0.0f, 0.0f, 0.0f};
    const math::Vec3 up = {0.0f, 1.0f, 0.0f};
    const math::Mat4 view = math::Mat4::lookAt(eye, center, up);

    // Проекция: перспектива или ортография.
    math::Mat4 proj;
    if (state.usePerspective) {
        proj = math::Mat4::perspective(math::radians(state.fovDegrees), aspect, 0.1f, 100.0f);
    } else {
        const float h = state.orthoHeight;
        const float w = h * aspect;
        proj = math::Mat4::ortho(-w, w, -h, h, 0.1f, 100.0f);
    }

    scene.uniform.model = model;
    scene.uniform.view = view;
    scene.uniform.proj = proj;
    scene.uniform.cameraPos = eye;
    scene.uniform._pad0 = 0.0f;

    updateUniformBuffer(scene.uniformBuffer, &scene.uniform, sizeof(scene.uniform));

    // -------------------------------------------------------------------------
    // 2. Запись командного буфера.
    // -------------------------------------------------------------------------
    VkCommandBuffer cb = fd.command_buffer;
    vkResetCommandBuffer(cb, 0);

    const VkCommandBufferBeginInfo beginInfo = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    vkBeginCommandBuffer(cb, &beginInfo);

    const VkClearValue clearValues[] = {
        { .color = {{0.05f, 0.05f, 0.08f, 1.0f}} },  // цвет фона
        { .depthStencil = {1.0f, 0} },               // начальная глубина
    };

    const VkRenderPassBeginInfo renderPassBegin = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = getRenderPass(),
        .framebuffer = fd.framebuffer,
        .renderArea = { .offset = {0, 0}, .extent = extent },
        .clearValueCount = 2,
        .pClearValues = clearValues,
    };
    vkCmdBeginRenderPass(cb, &renderPassBegin, VK_SUBPASS_CONTENTS_INLINE);

    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, scene.pipeline);

    // Viewport и scissor — динамические.
    const VkViewport viewport = {
        .x = 0.0f,
        .y = 0.0f,
        .width = static_cast<float>(extent.width),
        .height = static_cast<float>(extent.height),
        .minDepth = 0.0f,
        .maxDepth = 1.0f,
    };
    vkCmdSetViewport(cb, 0, 1, &viewport);

    const VkRect2D scissor = { .offset = {0, 0}, .extent = extent };
    vkCmdSetScissor(cb, 0, 1, &scissor);

    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            scene.pipelineLayout, 0, 1, &scene.descriptorSet,
                            0, nullptr);

    const VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(cb, 0, 1, &scene.vertexBuffer.buffer, offsets);
    vkCmdBindIndexBuffer(cb, scene.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);

    vkCmdDrawIndexed(cb, scene.indexCount, 1, 0, 0, 0);

    vkCmdEndRenderPass(cb);
    vkEndCommandBuffer(cb);
}

} // namespace application