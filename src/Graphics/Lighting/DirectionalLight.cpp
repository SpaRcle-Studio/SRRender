//
// Created by Nikita on 13.12.2020.
//

#include <Graphics/Lighting/DirectionalLight.h>
#include <Graphics/Lighting/LightSystem.h>
#include <Graphics/Render/RenderScene.h>

#include <Utils/ECS/Transform.h>
#include <Utils/Math/Curve.h>
#include <Utils/World/CelestialSystem.h>
#include <Utils/ECS/GameObject.h>

#include <Codegen/DirectionalLight.generated.hpp>

namespace SR_GRAPH_NS {
    const DirectionalLightParams& DirectionalLight::GetParams() const {
        return m_params;
    }

    void DirectionalLight::SetSkyColors(const SR_MATH_NS::FColor& sunsetSky, const SR_MATH_NS::FColor& daySky, const SR_MATH_NS::FColor& groundSky) {
        m_sunsetSky = sunsetSky;
        m_daySkyColor = daySky;
        m_groundSky = groundSky;
        UpdateLightParams();
    }

    void DirectionalLight::SetCelestialBody(CelestialBodyShading shading, float_t angularDiameter, float_t diskIntensity, const SR_MATH_NS::FColor& tint) {
        m_shading = shading;
        m_angularDiameter = angularDiameter;
        m_diskIntensity = diskIntensity;
        m_diskTint = tint;
        UpdateLightParams();
    }

    void DirectionalLight::UpdateLightParamsImpl() {
        // ------------------------------------------------------------
        // Direction
        // ------------------------------------------------------------
        m_params.direction = GetTransform()->Forward().Normalize();

        // ------------------------------------------------------------
        // Celestial body: disk size from radius and distance, reflected light by phase
        // ------------------------------------------------------------
        float_t intensity = m_intensity;
        float_t angularDiameter = m_angularDiameter;
        float_t diskIntensity = m_diskIntensity;

        /// Свет - на объекте тела или на его дочернем объекте (CelestialBody::orientedObject)
        SR_HTYPES_NS::SharedPtr<SR_UTILS_NS::CelestialBody> pBody = GetParent()->GetComponent<SR_UTILS_NS::CelestialBody>();
        if (!pBody) {
            if (auto&& pGameObject = GetGameObject(); pGameObject && pGameObject->GetParent()) {
                pBody = pGameObject->GetParent()->GetComponent<SR_UTILS_NS::CelestialBody>();
            }
        }

        auto&& pSystem = pBody ? SR_UTILS_NS::CelestialSystem::Find(TryGetScene()) : nullptr;

        /// Воздух опорного тела: без атмосферы нет покраснения у горизонта и голубого света неба
        float_t air = 1.f;
        if (auto&& pReference = pSystem ? pSystem->GetReferenceBody() : nullptr) {
            air = SR_MATH_NS::Clamp(pReference->GetAtmosphereDensity(), 0.f, 1.f);
        }

        if (pSystem && pSystem->GetReferenceBody() == pBody.Get()) {
            /// Наблюдатель на самом теле (оно опорное): свет тела не светит на него же, диска на небе нет
            intensity = 0.f;
            diskIntensity = 0.f;
        }
        else if (pBody && pBody->GetObserverDistance() > 0.0) {
            angularDiameter = SR_DEG(pBody->GetAngularRadius()) * 2.f * m_bodyDiskScale;

            const SR_MATH_NS::FVector3 toStar = pBody->GetStarDirection();
            if (m_shading == CelestialBodyShading::ReflectLight && !toStar.Empty()) {
                const float_t cosPhaseAngle = SR_MATH_NS::Clamp(SR_MATH_NS::FVector3::Dot(toStar, -pBody->GetObserverDirection()), -1.f, 1.f);
                const float_t phaseAngle = std::acos(cosPhaseAngle);
                /// фазовая функция ламбертовой сферы: полная фаза 1, четверть ~0.32, новая 0
                const float_t phase = (std::sin(phaseAngle) + (static_cast<float_t>(SR_PI) - phaseAngle) * cosPhaseAngle) / static_cast<float_t>(SR_PI);
                intensity *= SR_MAX(phase, 0.f);

                /// intensity задана для наблюдателя у родителя (Луна с Земли): дальше - слабее как 1/D^2
                if (pBody->GetSemiMajorAxis() > 0.0) {
                    const double_t ratio = pBody->GetSemiMajorAxis() / pBody->GetObserverDistance();
                    intensity *= static_cast<float_t>(SR_MIN(ratio * ratio, 4.0));
                }
            }
        }

        /// высота над горизонтом наблюдателя: на сферическом мире верх зависит от того, где он стоит
        const SR_MATH_NS::FVector3 observerUp = m_renderScene ? m_renderScene->GetLightSystem()->GetObserverUp() : SR_MATH_NS::FVector3::Up();

        const float_t sunHeight = SR_MATH_NS::Clamp(
            SR_MATH_NS::Dot(-m_params.direction, observerUp),
            0.0f,
            1.0f
        ) + m_skyHeightOffset;

        // ------------------------------------------------------------
        // Base sun color (Kelvin + Filter)
        // ------------------------------------------------------------
        const SR_MATH_NS::FColor tempColor = SR_MATH_NS::KelvinToRGB(m_temperature);
        SR_MATH_NS::FColor sunBaseColor = tempColor * m_filter;

        // ------------------------------------------------------------
        // Atmospheric absorption
        // ------------------------------------------------------------
        const float redLoss   = 1.0f;
        const float greenLoss = SR_MATH_NS::Mix(0.7f, 1.0f, sunHeight);
        const float blueLoss  = SR_MATH_NS::Mix(0.2f, 1.0f, sunHeight);

        const SR_MATH_NS::FColor atmosphereAbsorb(
            SR_MATH_NS::Mix(1.0f, redLoss, air),
            SR_MATH_NS::Mix(1.0f, greenLoss, air),
            SR_MATH_NS::Mix(1.0f, blueLoss, air)
        );

        SR_MATH_NS::FColor sunColor = sunBaseColor * atmosphereAbsorb;

        // ------------------------------------------------------------
        // Desaturate sun on sunset
        // ------------------------------------------------------------
        const float saturation = SR_MATH_NS::Mix(m_saturationMin, m_saturationMax, sunHeight);
        const float luminance = sunColor.x * 0.2126f + sunColor.y * 0.7152f + sunColor.z * 0.0722f;

        const SR_MATH_NS::FColor gray(luminance);

        sunColor = SR_MATH_NS::Mix(gray, sunColor, saturation);

        if (m_interactsWithSky) {
            // Чем ниже солнце — тем БЕЛЕЕ direct light
            const float skyInfluence = SR_MATH_NS::Curve::SmoothStep(0.0f, 0.35f, sunHeight);
            sunColor = SR_MATH_NS::Mix(
                SR_MATH_NS::FColor(1.0f),
                sunColor,
                skyInfluence
            );
        }

        m_params.lightColor = sunColor;

        // ------------------------------------------------------------
        // Intensity (SOFTER curve, Unity-like)
        // ------------------------------------------------------------
        /// сумерки: свет под горизонтом плавно гаснет (0..-10 градусов), а не обрывается
        const float_t rawHeight = SR_MATH_NS::Dot(-m_params.direction, observerUp);
        const float_t twilight = SR_MATH_NS::Curve::SmoothStep(-0.17f, 0.02f, rawHeight);

        /// у горизонта прямой свет не обрывается в ноль, а затухает вместе с сумерками
        const float visibility = SR_MATH_NS::Max(SR_MATH_NS::Pow(SR_MATH_NS::Max(sunHeight, 0.f), 0.6f), 0.15f * twilight) * twilight;
        m_params.intensity = intensity * visibility;
        /// вклад в окружение (небо/ambient) - для плавного смешивания солнца и луны в LightSystem
        m_params.environmentWeight = intensity * twilight;
        m_params.skyColor = SR_MATH_NS::Mix(m_sunsetSky, m_daySkyColor, sunHeight);

        if (m_interactsWithSky) {
            // Усиление горизонта
            const float horizon = 1.0f - sunHeight;
            const float horizonBoost = SR_MATH_NS::Curve::SmoothStep(0.0f, 0.5f, horizon);

            m_params.skyColor *= SR_MATH_NS::Mix(1.0f, 1.3f, horizonBoost);
        }

        //m_params.skyColor = SR_MATH_NS::Mix(
        //    SR_MATH_NS::FVector3(1.2f, 0.45f, 0.25f),
        //    SR_MATH_NS::FVector3(0.45f, 0.6f, 0.9f),
        //    sunHeight
        //);

        // ------------------------------------------------------------
        // Ground bounce
        // ------------------------------------------------------------

        /// без воздуха небо не подсвечивает тени, остается немного - иначе они совсем черные
        m_params.skyColor *= SR_MATH_NS::Mix(0.1f, 1.0f, air);
        m_params.groundColor = m_params.skyColor * m_groundSky;

        // ------------------------------------------------------------
        // Ambient
        // ------------------------------------------------------------
        if (m_interactsWithSky) {
            // Ambient доминирует (как в Unity)
            m_params.ambientIntensity = SR_MATH_NS::Mix(1.4f, 1.0f, sunHeight);
        }
        else {
            m_params.ambientIntensity = SR_MATH_NS::Mix(1.2f, 1.0f, sunHeight);
        }

        m_params.shadowStrength = SR_MATH_NS::Mix(m_shadowMin, m_shadowMax, sunHeight);

        // ------------------------------------------------------------
        // Celestial body (диск на небе)
        // ------------------------------------------------------------
        m_params.shading = m_shading;
        m_params.angularDiameter = angularDiameter;
        m_params.diskIntensity = diskIntensity;
        m_params.diskColor = sunBaseColor * m_diskTint;
        m_params.skyIlluminance = sunBaseColor * intensity;
    }
}
