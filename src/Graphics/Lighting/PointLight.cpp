//
// Created by Nikita on 13.12.2020.
//

#include <Graphics/Lighting/PointLight.h>

#include <Utils/ECS/Transform.h>

#include <Codegen/PointLight.generated.hpp>

namespace SR_GRAPH_NS {
    PointLight::PointLight()
        : Super()
    {
        m_intensity = 8.f;
    }

    float_t PointLight::GetLumensSolidAngle() const {
        return 4.f * static_cast<float_t>(SR_PI);
    }

    void PointLight::UpdateLightParamsImpl() {
        auto&& pTransform = GetTransform();

        m_localParams.position = pTransform->GetGlobalTranslation();
        m_localParams.direction = pTransform->Forward().Normalize();

        float_t candelas = SR_MAX(m_intensity, 0.f);
        if (m_intensityUnits == LightUnits::Lumens) {
            candelas /= GetLumensSolidAngle();
        }

        m_localParams.color = SR_MATH_NS::KelvinToRGB(m_temperature) * m_filter * candelas;
        m_localParams.attenuationRadius = SR_MAX(m_attenuationRadius, 0.01f);
        m_localParams.falloffExponent = m_useInverseSquaredFalloff ? 0.f : SR_MAX(m_lightFalloffExponent, 0.001f);
        m_localParams.spotScale = 0.f;
        m_localParams.spotOffset = 1.f;
        m_localParams.sourceRadius = SR_CLAMP(m_sourceRadius, 0.f, m_localParams.attenuationRadius);
        m_localParams.specularScale = SR_MAX(m_specularScale, 0.f);
        m_localParams.maxDrawDistance = SR_MAX(m_maxDrawDistance, 0.f);
        m_localParams.maxDistanceFadeRange = SR_MAX(m_maxDistanceFadeRange, 0.f);
        m_localParams.castShadows = m_castShadows;
        m_localParams.shadowBias = m_shadowBias;
        m_localParams.shadowSlopeBias = m_shadowSlopeBias;
    }
}
