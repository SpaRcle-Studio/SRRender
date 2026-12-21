//
// Created by Monika on 21.12.2026.
//

#include <Graphics/Pass/MotionVectorsPass.h>
#include <Graphics/Types/Camera.h>
#include <Graphics/Types/Shader.h>

#include <Codegen/MotionVectorsPass.generated.hpp>

namespace SR_GRAPH_NS {
    bool MotionVectorsPass::Init() {
        SetShader("Engine/Shaders/MotionVectors/motion-vectors.srsl");
        return Super::Init();
    }

    void MotionVectorsPass::UseSharedUniforms(SR_GTYPES_NS::Shader& shader) {
        static const SR_UTILS_NS::StringAtom cameraOffsetId = "motionCameraOffset";

        auto&& pCamera = GetCamera();
        if (!pCamera) {
            return;
        }

        const SR_MATH_NS::FVector3 offset = pCamera->GetMotionOffset();

        shader.SetMat4(SHADER_PREVIOUS_VIEW_MATRIX, pCamera->GetPreviousViewTranslate());
        shader.SetMat4(SHADER_PREVIOUS_PROJECTION_MATRIX, IsProjectionJitter() ? pCamera->GetRenderPreviousProjection() : pCamera->GetPreviousProjection());
        shader.SetVec4(cameraOffsetId, SR_MATH_NS::FVector4(offset.x, offset.y, offset.z, pCamera->IsMotionHistoryReset() ? 1.f : 0.f));
    }
}
