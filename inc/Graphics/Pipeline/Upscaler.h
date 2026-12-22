//
// Created by Monika on 22.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PIPELINE_UPSCALER_H
#define SR_ENGINE_GRAPHICS_PIPELINE_UPSCALER_H

#include <Graphics/stdInclude.h>

#include <Utils/Math/Vector2.h>

namespace SR_GRAPH_NS {
    /// Текстуры кадра, который записывается (ID по изображению свапчейна)
    struct UpscalerTargets {
        /// HDR-цвет до тонмаппинга, разрешение сцены
        int32_t colorTexture = SR_ID_INVALID;
        /// Глубина сцены, без MSAA
        int32_t depthTexture = SR_ID_INVALID;
        /// uv прошлого кадра минус uv текущего, разрешение сцены
        int32_t motionVectorsTexture = SR_ID_INVALID;
        /// Результат в разрешении вывода, кадровый буфер с colorStorage
        int32_t outputTexture = SR_ID_INVALID;
    };

    struct UpscalerFrameParams {
        /// Сдвиг проекции в NDC: в пиксели переводится по размеру входного цвета, вьюпорт камеры может с ним не совпадать
        SR_MATH_NS::FVector2 jitterNDC;
        float_t frameTimeDeltaMs = 16.6f;
        float_t cameraNear = 0.1f;
        float_t cameraFar = 1000.f;
        float_t verticalFovRadians = 1.f;
        float_t sharpness = 0.f;
        /// 0 - новейшая доступная
        uint8_t majorVersion = 0;
        bool reset = false;
        bool depthInverted = false;
        bool depthInfinite = false;
    };
}

#endif //SR_ENGINE_GRAPHICS_PIPELINE_UPSCALER_H
