//
// Created by Monika on 22.12.2026.
//

#include <Graphics/Pass/TemporalAAPass.h>
#include <Graphics/Types/Camera.h>
#include <Graphics/Types/Shader.h>

#include <Codegen/TemporalAAPass.generated.hpp>

namespace SR_GRAPH_NS {
    bool TemporalAAPass::Init() {
        SetShader("Engine/Shaders/TAA/taa.srsl");

        if (stage == TemporalAAPassStage::CopyHistory) {
            if (auto&& pMaterialData = GetMaterial()->GetMaterialData()) {
                pMaterialData->AddShaderDefine("SR_TAA_COPY_HISTORY");
            }
        }

        m_resetFrames = 2;

        return Super::Init();
    }

    void TemporalAAPass::OnResize(const SR_MATH_NS::UVector2& size) {
        m_resetFrames = 2;
        Super::OnResize(size);
    }

    void TemporalAAPass::UseSharedUniforms(SR_GTYPES_NS::Shader& shader) {
        if (stage != TemporalAAPassStage::Resolve) {
            return;
        }

        static const SR_UTILS_NS::StringAtom taaParamsId = "taaParams";
        static const SR_UTILS_NS::StringAtom taaReactiveId = "taaReactive";

        bool isReset = m_resetFrames > 0;
        if (m_resetFrames > 0) {
            --m_resetFrames;
        }

        if (auto&& pCamera = GetCamera()) {
            isReset = isReset || pCamera->IsMotionHistoryReset();
        }

        shader.SetVec4(taaParamsId, SR_MATH_NS::FVector4(
            SR_MATH_NS::Clamp(currentFrameWeight, 0.01f, 1.f),
            SR_MATH_NS::Clamp(movingFrameWeight, 0.01f, 1.f),
            1.f / SR_MATH_NS::Max(movingPixels, 0.01f),
            isReset ? 1.f : 0.f
        ));
        shader.SetVec4(taaReactiveId, SR_MATH_NS::FVector4(
            SR_MATH_NS::Clamp(reactiveWeight, 0.f, 1.f),
            SR_MATH_NS::Max(varianceClipGamma, 0.1f),
            0.f,
            0.f
        ));
    }
}
