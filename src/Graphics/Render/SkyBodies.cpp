//
// Created by Monika on 29.11.2026.
//

#include <Graphics/Render/SkyBodies.h>
#include <Graphics/Pipeline/ShaderUtils.h>
#include <Graphics/Types/Shader.h>

#include <Utils/World/Scene.h>
#include <Utils/World/CelestialSystem.h>
#include <Utils/Math/Curve.h>

namespace SR_GRAPH_NS {
    void SkyBodies::Update(const SR_WORLD_NS::Scene* pScene, float_t cameraFar) {
        SR_TRACY_ZONE;

        m_count = 0;

        auto&& pSystem = SR_UTILS_NS::CelestialSystem::Find(pScene);
        UpdateReference(pSystem ? pSystem->GetReferenceBody() : nullptr, cameraFar);
        if (!pSystem) {
            return;
        }

        /// Вблизи тело рисует уже не небо (поверхность, прокси) - на небе только дальние
        constexpr double_t minDistanceInRadii = 3.0;

        for (auto&& pComponent : pScene->GetActiveComponents<SR_UTILS_NS::CelestialBody>()) {
            auto&& pBody = static_cast<const SR_UTILS_NS::CelestialBody*>(pComponent);
            if (!pBody->IsDrawInSky() || pBody == pSystem->GetReferenceBody()) {
                continue;
            }

            const double_t distance = pBody->GetObserverDistance();
            if (distance <= pBody->GetRadius() * minDistanceInRadii) {
                continue;
            }

            const float_t angularRadius = pBody->GetAngularRadius();
            const float_t weight = angularRadius * angularRadius * pBody->GetSkyBrightness();
            if (weight <= 0.f) {
                continue;
            }

            uint32_t index = m_count;
            if (m_count == SKY_BODIES_MAX) {
                index = 0;
                for (uint32_t i = 1; i < SKY_BODIES_MAX; ++i) {
                    if (m_weights[i] < m_weights[index]) {
                        index = i;
                    }
                }

                if (m_weights[index] >= weight) {
                    continue;
                }
            }
            else {
                ++m_count;
            }

            const SR_MATH_NS::FVector3 direction = pBody->GetObserverDirection();
            const SR_MATH_NS::FVector3 star = pBody->GetStarDirection();
            const SR_MATH_NS::FColor& color = pBody->GetSkyColor();

            m_directions[index] = SR_MATH_NS::FVector4(direction.x, direction.y, direction.z, angularRadius);
            m_stars[index] = SR_MATH_NS::FVector4(star.x, star.y, star.z, pBody->GetSkyBands());
            m_colors[index] = SR_MATH_NS::FVector4(color.r, color.g, color.b, pBody->GetSkyBrightness());
            m_atmospheres[index] = GetAtmosphereRim(pBody);
            m_weights[index] = weight;
        }
    }

    void SkyBodies::UpdateReference(const SR_UTILS_NS::CelestialBody* pReference, float_t cameraFar) {
        m_referenceVisibility = 1.f;

        if (!pReference) {
            m_atmosphereParams = SR_MATH_NS::FVector4(1.f, 8000.f, 1.f, 1.f);
            m_atmosphereColor = SR_MATH_NS::FVector4(1.f, 1.f, 1.f, 0.f);
            m_referenceBody = SR_MATH_NS::FVector4(0.3f, 0.3f, 0.3f, 0.f);
            return;
        }

        /// Сфера - номинальный радиус, рельеф местами ниже: когда горизонт ближе дальней плоскости, весь видимый диск
        /// рисует геометрия поверхности, а сфера только выступала бы ободком над её краем
        if (pReference->GetSurfaceObject() && cameraFar > 0.f) {
            const double_t distance = pReference->GetObserverDistance();
            const double_t radius = pReference->GetRadius();
            const double_t horizon = distance > radius ? std::sqrt(distance * distance - radius * radius) : 0.0;
            m_referenceVisibility = SR_MATH_NS::Curve::SmoothStep(0.6f * cameraFar, 0.9f * cameraFar, static_cast<float_t>(horizon));
        }

        const SR_MATH_NS::FColor& tint = pReference->GetAtmosphereColor();
        const SR_MATH_NS::FColor& color = pReference->GetSkyColor();

        m_atmosphereParams = SR_MATH_NS::FVector4(
            SR_MAX(pReference->GetAtmosphereDensity(), 0.f),
            SR_MAX(pReference->GetAtmosphereHeight(), 1.f),
            SR_MAX(pReference->GetAtmosphereHaze(), 0.f),
            pReference->GetSurfaceObject() ? 1.f : 2.f
        );
        m_atmosphereColor = SR_MATH_NS::FVector4(tint.r, tint.g, tint.b, 0.f);
        const float_t brightness = pReference->GetSkyBrightness();
        m_referenceBody = SR_MATH_NS::FVector4(color.r * brightness, color.g * brightness, color.b * brightness, pReference->GetSkyBands());
    }

    SR_MATH_NS::FVector4 SkyBodies::GetAtmosphereRim(const SR_UTILS_NS::CelestialBody* pBody) {
        const float_t density = pBody->GetAtmosphereDensity();
        if (density <= 0.f || pBody->GetRadius() <= 0.0) {
            return SR_MATH_NS::FVector4(0.f, 0.f, 0.f, 0.f);
        }

        /// коэффициенты рэлеевского рассеяния - те же, что ATMO_BETA_R в atmosphere.srsl
        const SR_MATH_NS::FColor& tint = pBody->GetAtmosphereColor();
        SR_MATH_NS::FVector3 rayleigh(5.802f * tint.r, 13.558f * tint.g, 33.1f * tint.b);
        const float_t maxComponent = SR_MAX(SR_MAX(rayleigh.x, rayleigh.y), SR_MAX(rayleigh.z, 1e-4f));
        rayleigh = rayleigh / maxComponent;

        const SR_MATH_NS::FColor& surface = pBody->GetSkyColor();
        const float_t haze = SR_MATH_NS::Clamp(pBody->GetAtmosphereHaze() * 0.15f, 0.f, 0.8f);
        const float_t strength = SR_MATH_NS::Clamp(density, 0.f, 2.f);

        const float_t thickness = static_cast<float_t>(4.0 * static_cast<double_t>(pBody->GetAtmosphereHeight()) / pBody->GetRadius());

        return SR_MATH_NS::FVector4(
            SR_MATH_NS::Mix(rayleigh.x, surface.r, haze) * strength,
            SR_MATH_NS::Mix(rayleigh.y, surface.g, haze) * strength,
            SR_MATH_NS::Mix(rayleigh.z, surface.b, haze) * strength,
            SR_MATH_NS::Clamp(thickness, 0.f, 1.f)
        );
    }

    void SkyBodies::UseUniforms(SR_GTYPES_NS::Shader& shader) const {
        shader.SetInt(SHADER_SKY_BODY_COUNT, static_cast<int32_t>(m_count));
        shader.SetValue<false>(SHADER_SKY_BODY_DIRECTIONS, m_directions.data());
        shader.SetValue<false>(SHADER_SKY_BODY_STARS, m_stars.data());
        shader.SetValue<false>(SHADER_SKY_BODY_COLORS, m_colors.data());
        shader.SetValue<false>(SHADER_SKY_BODY_ATMOSPHERES, m_atmospheres.data());
        shader.SetVec4(SHADER_SKY_REFERENCE_BODY, m_referenceBody);
        shader.SetFloat(SHADER_SKY_REFERENCE_VISIBILITY, m_referenceVisibility);
    }

    void SkyBodies::UseAtmosphereUniforms(SR_GTYPES_NS::Shader& shader) const {
        shader.SetVec4(SHADER_ATMOSPHERE_PARAMS, m_atmosphereParams);
        shader.SetVec4(SHADER_ATMOSPHERE_COLOR, m_atmosphereColor);
    }
}
