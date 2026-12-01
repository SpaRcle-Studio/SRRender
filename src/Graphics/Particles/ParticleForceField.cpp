//
// Created by Monika on 01.12.2026.
//

#include <Graphics/Particles/ParticleForceField.h>
#include <Graphics/Particles/ParticleSimulation.h>
#include <Graphics/Render/RenderScene.h>

#include <Utils/ECS/SceneObject.h>
#include <Utils/ECS/TagManager.h>
#include <Utils/ECS/Transform.h>
#include <Utils/World/Scene.h>

#include <Codegen/ParticleForceField.generated.hpp>

namespace SR_GRAPH_NS {
    void ParticleForceField::OnEnable() {
        RegisterField();
        Super::OnEnable();
    }

    void ParticleForceField::OnDisable() {
        UnregisterField();
        Super::OnDisable();
    }

    void ParticleForceField::OnDestroy() {
        UnregisterField();
        Super::OnDestroy();
    }

    void ParticleForceField::RegisterField() {
        if (m_isRegistered) {
            return;
        }

        if (auto&& pRenderScene = TryGetRenderScene()) {
            pRenderScene->GetParticleUpdater().RegisterForceField(this);
            m_isRegistered = true;
        }
    }

    void ParticleForceField::UnregisterField() {
        if (!m_isRegistered) {
            return;
        }

        m_isRegistered = false;

        if (auto&& pRenderScene = TryGetRenderScene()) {
            pRenderScene->GetParticleUpdater().UnregisterForceField(this);
        }
    }

    ParticleForceField::RenderScenePtr ParticleForceField::TryGetRenderScene() const {
        if (m_renderScene) {
            return m_renderScene;
        }

        auto&& pScene = TryGetScene();
        if (!pScene) {
            return m_renderScene;
        }

        m_renderScene = dynamic_cast<RenderScene*>(pScene->GetModule("Render"));
        return m_renderScene;
    }

    void ParticleForceField::FillData(ParticleForceFieldData& data) const {
        SR_MATH_NS::Matrix4x4 matrix = SR_MATH_NS::Matrix4x4::Identity();
        if (auto&& pTransform = GetTransform()) {
            matrix = pTransform->GetMatrix();
        }

        const auto toVector3 = [](const SR_MATH_NS::FVector4& vector) {
            return SR_MATH_NS::FVector3(vector.x, vector.y, vector.z);
        };

        /// Направления поворачиваются вместе с объектом, но масштаб не меняет их величину
        const SR_MATH_NS::FVector3 origin = toVector3(matrix.TransformPoint(SR_MATH_NS::FVector3(0.f, 0.f, 0.f)));
        const auto rotate = [&](const SR_MATH_NS::FVector3& direction) {
            const float_t length = direction.Length();
            if (length < 1e-6f) {
                return SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            }

            const SR_MATH_NS::FVector3 transformed = toVector3(matrix.TransformPoint(direction)) - origin;
            const float_t transformedLength = transformed.Length();
            return transformedLength > 1e-6f ? transformed * (length / transformedLength) : SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        };

        data.inverseMatrix = matrix.Inverse();
        data.center = origin;
        data.axis = rotate(SR_MATH_NS::FVector3(0.f, 1.f, 0.f));
        data.directional = rotate(m_directional);
        data.isBox = m_shape == ParticleForceFieldShape::Box;
        data.extents = data.isBox ? m_boxSize * 0.5f : SR_MATH_NS::FVector3(m_radius, m_radius, m_radius);
        data.gravity = m_gravity;
        data.rotationSpeed = m_rotationSpeed * static_cast<float_t>(SR_PI / 180.0);
        data.rotationAttraction = SR_MAX(m_rotationAttraction, 0.f);
        data.drag = SR_MAX(m_drag, 0.f);
        data.tagMask = 0;

        if (auto&& pSceneObject = GetSceneObject()) {
            data.tagMask = SR_UTILS_NS::TagManager::Instance().TagToMask(pSceneObject->GetTag());
        }
    }
}
