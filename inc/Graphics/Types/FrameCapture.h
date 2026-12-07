//
// Created by Codex on 25.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_TYPES_FRAME_CAPTURE_H
#define SR_ENGINE_GRAPHICS_TYPES_FRAME_CAPTURE_H

#include <Graphics/stdInclude.h>

#include <Utils/ECS/Component.h>

namespace SR_GRAPH_NS {
    class Pipeline;
    class RenderScene;
}

namespace SR_GTYPES_NS {
    struct FrameCaptureTarget {
        SR_HTYPES_NS::Ref<SR_GRAPH_NS::Pipeline> pPipeline;
        uint64_t request = SR_ID_INVALID;
        uint32_t width = 0;
        uint32_t height = 0;
    };

    /// @category(Render)
    class SR_GRAPHICS_DLL_API FrameCapture : public SR_UTILS_NS::Component {
        SR_CLASS()
    public:
        ~FrameCapture() override;
        /// @method
        bool Request();
        /// @method @evaluate
        bool IsReady() const;
        /// @method
        SR_UTILS_NS::String FetchPng(uint32_t width, uint32_t height);
        /// @method
        void Cancel();

        /// Пустая строка - запрос создан, иначе причина отказа
        SR_NODISCARD static SR_UTILS_NS::String RequestTarget(SR_GRAPH_NS::RenderScene* pRenderScene, FrameCaptureTarget& target);
        SR_NODISCARD static bool IsTargetReady(const FrameCaptureTarget& target);
        static bool ReadTarget(const FrameCaptureTarget& target, SR_UTILS_NS::Vector<SR_MATH_NS::FColor>& pixels);
        static void ReleaseTarget(FrameCaptureTarget& target);
        /// RGB PNG размера width x height из кадра sourceWidth x sourceHeight: центр кадра в пропорциях результата
        SR_NODISCARD static SR_UTILS_NS::String EncodePng(const SR_UTILS_NS::Vector<SR_MATH_NS::FColor>& pixels,
            uint32_t sourceWidth, uint32_t sourceHeight, uint32_t width, uint32_t height);

    private:
        FrameCaptureTarget m_target;
    };
}

#endif // SR_ENGINE_GRAPHICS_TYPES_FRAME_CAPTURE_H
