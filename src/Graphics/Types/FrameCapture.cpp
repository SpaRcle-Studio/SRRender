//
// Created by Codex on 25.11.2026.
//

#include <Graphics/Types/FrameCapture.h>
#include <Graphics/Types/Camera.h>
#include <Graphics/Types/Framebuffer.h>
#include <Graphics/Render/RenderScene.h>
#include <Graphics/Render/RenderContext.h>
#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Loaders/TextureLoader.h>
#include <Graphics/Window/Window.h>
#include <Graphics/Window/BasicWindowImpl.h>

#include <Utils/World/Scene.h>

#include <Codegen/FrameCapture.generated.hpp>

namespace SR_GTYPES_NS {
    static constexpr uint32_t FRAME_CAPTURE_MAX_SIZE = 8192;

    FrameCapture::~FrameCapture() {
        Cancel();
    }

    void FrameCapture::Cancel() {
        ReleaseTarget(m_target);
    }

    bool FrameCapture::Request() {
        SR_TRACY_ZONE;
        Cancel();
        auto&& pScene = TryGetScene();
        auto&& pRender = pScene ? dynamic_cast<SR_GRAPH_NS::RenderScene*>(pScene->GetModule("Render")) : nullptr;
        return pRender && RequestTarget(pRender, m_target).empty();
    }

    bool FrameCapture::IsReady() const {
        return IsTargetReady(m_target);
    }

    SR_UTILS_NS::String FrameCapture::FetchPng(uint32_t width, uint32_t height) {
        SR_TRACY_ZONE;
        if (!IsReady() || width == 0 || height == 0 || width > FRAME_CAPTURE_MAX_SIZE || height > FRAME_CAPTURE_MAX_SIZE) {
            return {};
        }

        SR_UTILS_NS::Vector<SR_MATH_NS::FColor> pixels;
        if (!ReadTarget(m_target, pixels)) {
            Cancel();
            return {};
        }

        auto result = EncodePng(pixels, m_target.width, m_target.height, width, height);
        Cancel();
        return result;
    }

    SR_UTILS_NS::String FrameCapture::RequestTarget(SR_GRAPH_NS::RenderScene* pRenderScene, FrameCaptureTarget& target) {
        SR_TRACY_ZONE;
        ReleaseTarget(target);

        auto pCamera = pRenderScene ? pRenderScene->GetMainCamera() : nullptr;
        auto pContext = pRenderScene ? pRenderScene->GetContext() : nullptr;
        if (!pCamera || !pContext) {
            return "no main camera to capture";
        }

        SR_HTYPES_NS::Ref<Framebuffer> pFramebuffer;
        if (pCamera->IsEditorCamera()) {
            pFramebuffer = pContext->FindFramebuffer(pContext->GetSettings().editorSceneImageName, pCamera.Get());
            if (!pFramebuffer || pFramebuffer->IsFramebufferDead()) {
                return "the editor scene view has no framebuffer";
            }
            target.width = pFramebuffer->GetWidth();
            target.height = pFramebuffer->GetHeight();
        }
        else {
            auto pWindow = pContext->GetWindow();
            auto&& pWindowImpl = pWindow ? pWindow->GetBaseWindow() : nullptr;
            if (!pWindowImpl) {
                return "no window to capture";
            }
            target.width = pWindowImpl->GetSurfaceWidth();
            target.height = pWindowImpl->GetSurfaceHeight();
        }

        if (target.width == 0 || target.height == 0 || target.width > FRAME_CAPTURE_MAX_SIZE || target.height > FRAME_CAPTURE_MAX_SIZE) {
            return "invalid capture size {}x{} (minimized window?)"_format(target.width, target.height);
        }

        target.pPipeline = pRenderScene->GetPipeline();
        target.request = target.pPipeline ? target.pPipeline->RequestFrameCapture(pFramebuffer, target.width, target.height) : SR_ID_INVALID;
        if (target.request == SR_ID_INVALID) {
            target.pPipeline = nullptr;
            return "the render pipeline refused the capture";
        }

        return {};
    }

    bool FrameCapture::IsTargetReady(const FrameCaptureTarget& target) {
        return target.pPipeline && target.request != SR_ID_INVALID && target.pPipeline->IsFrameCaptureReady(target.request);
    }

    bool FrameCapture::ReadTarget(const FrameCaptureTarget& target, SR_UTILS_NS::Vector<SR_MATH_NS::FColor>& pixels) {
        SR_TRACY_ZONE;
        if (!IsTargetReady(target)) {
            return false;
        }
        pixels.resize(static_cast<uint64_t>(target.width) * target.height);
        return target.pPipeline->GetFrameCaptureResult(target.request, pixels.data());
    }

    void FrameCapture::ReleaseTarget(FrameCaptureTarget& target) {
        if (target.pPipeline && target.request != SR_ID_INVALID) {
            target.pPipeline->ReleaseFrameCapture(target.request);
        }
        target.request = SR_ID_INVALID;
        target.pPipeline = nullptr;
    }

    SR_UTILS_NS::String FrameCapture::EncodePng(const SR_UTILS_NS::Vector<SR_MATH_NS::FColor>& pixels,
        uint32_t sourceWidth, uint32_t sourceHeight, uint32_t width, uint32_t height)
    {
        SR_TRACY_ZONE;
        if (width == 0 || height == 0 || pixels.size() < static_cast<uint64_t>(sourceWidth) * sourceHeight) {
            return {};
        }

        SR_UTILS_NS::Vector<uint8_t> rgb(static_cast<uint64_t>(width) * height * 3);
        // Center-crop to the requested aspect ratio, excluding letterbox bars.
        const uint32_t cropWidth = SR_MIN(sourceWidth, static_cast<uint32_t>(static_cast<uint64_t>(sourceHeight) * width / height));
        const uint32_t cropHeight = SR_MIN(sourceHeight, static_cast<uint32_t>(static_cast<uint64_t>(sourceWidth) * height / width));
        const auto channelByte = [](float_t value) -> uint8_t {
            return std::isfinite(value) ? static_cast<uint8_t>(SR_CLAMP(value, 0.f, 1.f) * 255.f) : 0;
        };
        for (uint32_t y = 0; y < height; ++y) {
            for (uint32_t x = 0; x < width; ++x) {
                const uint32_t sourceX = (sourceWidth - cropWidth) / 2 + static_cast<uint64_t>(x) * cropWidth / width;
                const uint32_t sourceY = (sourceHeight - cropHeight) / 2 + static_cast<uint64_t>(y) * cropHeight / height;
                auto&& color = pixels[static_cast<uint64_t>(sourceY) * sourceWidth + sourceX];
                rgb[(static_cast<uint64_t>(y) * width + x) * 3] = channelByte(color.r);
                rgb[(static_cast<uint64_t>(y) * width + x) * 3 + 1] = channelByte(color.g);
                rgb[(static_cast<uint64_t>(y) * width + x) * 3 + 2] = channelByte(color.b);
            }
        }
        return SR_GRAPH_NS::TextureLoader::EncodeRgbPng(rgb.data(), width, height);
    }
}
