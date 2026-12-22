//
// Created by Monika on 22.12.2026.
//

#include <Graphics/Pass/UpscalerPass.h>
#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Pipeline/FidelityFXLibrary.h>
#include <Graphics/Render/IRenderTechnique.h>
#include <Graphics/Render/RenderContext.h>
#include <Graphics/Types/Camera.h>
#include <Graphics/Types/Framebuffer.h>

#include <Codegen/UpscalerPass.generated.hpp>

namespace SR_GRAPH_NS {
    bool UpscalerPass::Init() {
        m_upscalerId = GetPipeline()->AllocateUpscaler();
        if (m_upscalerId == SR_ID_INVALID) {
            SR_ERROR("UpscalerPass::Init() : upscaler is not available!");
            FidelityFXLibrary::Instance().MarkUnsupported("the pipeline has no upscaler");
        }

        m_resetFrames = 2;

        return Super::Init();
    }

    void UpscalerPass::DeInit() {
        if (m_upscalerId != SR_ID_INVALID) {
            GetPipeline()->FreeUpscaler(&m_upscalerId);
        }
        Super::DeInit();
    }

    void UpscalerPass::OnResize(const SR_MATH_NS::UVector2& size) {
        m_resetFrames = 2;
        Super::OnResize(size);
    }

    bool UpscalerPass::Render() {
        SR_TRACY_ZONE;

        if (m_upscalerId == SR_ID_INVALID || !GetTechnique()) {
            return false;
        }

        const uint8_t frame = GetPipeline()->GetCurrentImageIndex();

        auto&& getFrameBuffer = [this](SR_UTILS_NS::StringAtom name) -> SR_GTYPES_NS::Framebuffer* {
            auto&& pController = GetTechnique()->GetFrameBufferController(name);
            if (!pController) {
                return nullptr;
            }
            auto&& pFrameBuffer = pController->GetFramebuffer();
            if (!pFrameBuffer || !pFrameBuffer->Update()) {
                return nullptr;
            }
            return pFrameBuffer.Get();
        };

        auto&& pColor = getFrameBuffer(colorFrameBuffer);
        auto&& pDepth = getFrameBuffer(depthFrameBuffer);
        auto&& pMotionVectors = getFrameBuffer(motionVectorsFrameBuffer);
        auto&& pOutput = getFrameBuffer(outputFrameBuffer);

        if (!pColor || !pDepth || !pMotionVectors || !pOutput) {
            SR_ERROR("UpscalerPass::Render() : frame buffers are not ready!");
            return false;
        }

        UpscalerTargets targets;
        targets.colorTexture = pColor->GetColorTexture(0, frame);
        targets.depthTexture = pDepth->GetDepthTexture(-1, frame);
        targets.motionVectorsTexture = pMotionVectors->GetColorTexture(0, frame);
        targets.outputTexture = pOutput->GetColorTexture(0, frame);

        GetPipeline()->DispatchUpscaler(m_upscalerId, targets);

        return false;
    }

    void UpscalerPass::Update() {
        if (m_upscalerId == SR_ID_INVALID) {
            return;
        }

        auto&& pCamera = GetCamera();
        if (!pCamera) {
            return;
        }

        UpscalerFrameParams params;
        params.jitterNDC = pCamera->GetProjectionJitterNDC();
        params.frameTimeDeltaMs = SR_HTYPES_NS::Time::Instance().DeltaTime() * 1000.f;
        params.cameraNear = pCamera->GetNear();
        params.cameraFar = pCamera->GetFar();
        params.verticalFovRadians = SR_RAD(pCamera->GetFOV());
        params.sharpness = sharpness;
        params.majorVersion = GetRenderContext()->GetActiveGraphicsSettings().GetUpscalerMajorVersion();
        params.reset = m_resetFrames > 0 || pCamera->IsMotionHistoryReset();
        params.depthInverted = GetPipeline()->IsReverseDepth();
        params.depthInfinite = GetPipeline()->IsReverseDepth();

        if (m_resetFrames > 0) {
            --m_resetFrames;
        }

        GetPipeline()->SetUpscalerFrameParams(m_upscalerId, params);
    }
}
