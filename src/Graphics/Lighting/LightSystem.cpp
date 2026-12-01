//
// Created by Monika on 22.05.2023.
//

#include <Graphics/Render/RenderScene.h>
#include <Graphics/Clouds/VolumetricClouds.h>
#include <Graphics/Lighting/LightSystem.h>
#include <Graphics/Lighting/ILightComponent.h>
#include <Graphics/Lighting/DirectionalLight.h>
#include <Graphics/Types/Mesh.h>
#include <Graphics/Types/Shader.h>
#include <Graphics/Pipeline/ShaderUtils.h>

#include <Utils/Math/Curve.h>

namespace SR_GRAPH_NS {
    LightSystem::LightSystem(RenderScenePtr pRenderScene)
        : Super()
        , m_renderScene(pRenderScene)
    {
        m_directionalLightParams.direction = SR_MATH_NS::FVector3(20, 60, 5).Normalize();
        m_directionalLightParams.lightColor = SR_MATH_NS::FColor(1.0f, 0.95f, 0.85f);

        m_secondaryDirectionalLightParams.direction = -m_directionalLightParams.direction;
        m_secondaryDirectionalLightParams.intensity = 0.f;
        m_secondaryDirectionalLightParams.diskIntensity = 0.f;
    }

    LightSystem::~LightSystem() {
        for (auto& lightSet : m_lights) {
            SRAssert(lightSet.empty());
        }
    }

    void LightSystem::Register(ILightComponent* pLightComponent) {
        if (!SRVerify(pLightComponent)) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        const uint32_t index = SR_UTILS_NS::EnumReflector::AsInt(pLightComponent->GetLightType());

        if (m_lights[index].find(pLightComponent) != m_lights[index].end()) {
            SRHalt("LightSystem::Register() : light component is already registered!");
            return;
        }

        m_lights[index].insert(pLightComponent);
        m_renderScene->SetDirty();

        pLightComponent->UpdateLightParams();
        OnLightChanged(pLightComponent);
    }

    void LightSystem::Remove(ILightComponent* pLightComponent) {
        if (!SRVerify(pLightComponent)) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        const uint32_t index = SR_UTILS_NS::EnumReflector::AsInt(pLightComponent->GetLightType());

        auto&& pIt = m_lights[index].find(pLightComponent);
        if (pIt == m_lights[index].end()) {
            SRHalt("LightSystem::Remove() : light component is not registered!");
            return;
        }

        m_lights[index].erase(pIt);

        if (pLightComponent->GetLightType() == LightType::Directional) {
            UpdateDirectionalLights();
        }

        m_renderScene->SetDirty();
    }

    void LightSystem::OnLightChanged(ILightComponent* pLightComponent) {
        SR_TRACY_ZONE;

        if (!SRVerify(pLightComponent)) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        const auto type = pLightComponent->GetLightType();
        const uint32_t index = SR_UTILS_NS::EnumReflector::AsInt(type);
        auto&& pIt = m_lights[index].find(pLightComponent);
        if (pIt == m_lights[index].end()) {
            SRHalt("LightSystem::OnLightChanged() : light component is not registered!");
            return;
        }

        /// Без SetDirty: параметры света доходят до шейдеров uniform'ами в Update проходов каждый кадр и могут
        /// меняться каждый кадр, а SetDirty перезаписывает командные буферы всей сцены во всех кадрах swapchain.
        /// Перезапись нужна только при смене набора источников - Register/Remove
        if (type == LightType::Directional) {
            UpdateDirectionalLights();
        }
    }

    void LightSystem::SetObserverUp(const SR_MATH_NS::FVector3& up, bool forceUpdate) {
        /// ~0.25 градуса: на планете 20 км это ~90 м пути, высота солнца меняется незаметно
        constexpr float_t minChangeCos = 0.99999f;
        const bool isOvercastChanged = !SR_EQUALS(GetOvercast(), m_appliedOvercast);
        if (!forceUpdate && !isOvercastChanged && SR_MATH_NS::Dot(m_observerUp, up) > minChangeCos) {
            return;
        }

        SR_TRACY_ZONE;

        m_observerUp = up;

        /// параметры направленного света (цвет, яркость, сумерки) зависят от высоты над горизонтом наблюдателя
        for (ILightComponent* pLight : m_lights[SR_UTILS_NS::EnumReflector::AsInt(LightType::Directional)]) {
            pLight->UpdateLightParams();
        }

        UpdateDirectionalLights();
    }

    const DirectionalLightParams& LightSystem::GetDirectionalLightParams() const noexcept {
        return m_directionalLightParams;
    }

    const DirectionalLightParams& LightSystem::GetSecondaryDirectionalLightParams() const noexcept {
        return m_secondaryDirectionalLightParams;
    }

    void LightSystem::UpdateDirectionalLights() {
        /// Основной свет (тени, ambient) - самый яркий в данный момент, как солнце днем и луна ночью.
        /// Второй по яркости рисуется на небе и учитывается облаками.
        auto&& lights = m_lights[SR_UTILS_NS::EnumReflector::AsInt(LightType::Directional)];

        const DirectionalLight* pPrimary = nullptr;
        const DirectionalLight* pSecondary = nullptr;

        for (ILightComponent* pLight : lights) {
            auto&& pDirectional = static_cast<const DirectionalLight*>(pLight);
            const float_t intensity = pDirectional->GetParams().intensity + pDirectional->GetParams().environmentWeight * 0.01f;

            auto&& weightOf = [](const DirectionalLight* pL) {
                return pL->GetParams().intensity + pL->GetParams().environmentWeight * 0.01f;
            };

            if (!pPrimary || intensity > weightOf(pPrimary)) {
                pSecondary = pPrimary;
                pPrimary = pDirectional;
            }
            else if (!pSecondary || intensity > weightOf(pSecondary)) {
                pSecondary = pDirectional;
            }
        }

        if (pPrimary) {
            m_directionalLightParams = pPrimary->GetParams();
        }

        m_hasSecondaryDirectionalLight = pSecondary != nullptr;
        m_secondaryDirectionalLightParams = pSecondary ? pSecondary->GetParams() : DirectionalLightParams();
        if (!pSecondary) {
            /// нулевое направление дает NaN в шейдерах неба
            m_secondaryDirectionalLightParams.intensity = 0.f;
            m_secondaryDirectionalLightParams.diskIntensity = 0.f;
            m_secondaryDirectionalLightParams.direction = -m_directionalLightParams.direction;
        }

        /// Плавный переход день/ночь: окружение (небо, земля, ambient) смешивается по вкладу обоих светил,
        /// а не переключается скачком, когда меняется самый яркий свет.
        if (pPrimary && pSecondary) {
            auto&& a = pPrimary->GetParams();
            auto&& b = pSecondary->GetParams();
            const float_t sum = a.environmentWeight + b.environmentWeight;
            const float_t w = sum > 1e-5f ? a.environmentWeight / sum : 1.f;

            m_directionalLightParams.skyColor = SR_MATH_NS::Mix(b.skyColor, a.skyColor, w);
            m_directionalLightParams.groundColor = SR_MATH_NS::Mix(b.groundColor, a.groundColor, w);
            m_directionalLightParams.ambientIntensity = SR_MATH_NS::Mix(b.ambientIntensity, a.ambientIntensity, w);
        }

        /// тень слабого света (луна) не должна быть такой же контрастной, как от солнца
        if (pPrimary) {
            const float_t shadowVisibility = SR_MATH_NS::Curve::SmoothStep(0.f, 0.6f, m_directionalLightParams.intensity);
            m_directionalLightParams.shadowStrength *= SR_MATH_NS::Mix(0.25f, 1.f, shadowVisibility);
        }

        /// звезды видны, когда все излучающие светила (солнце) под горизонтом
        float_t emitterHeight = -1.f;
        for (ILightComponent* pLight : lights) {
            auto&& params = static_cast<const DirectionalLight*>(pLight)->GetParams();
            if (params.shading == CelestialBodyShading::Emission) {
                emitterHeight = SR_MATH_NS::Max(emitterHeight, SR_MATH_NS::Dot(-params.direction, m_observerUp));
            }
        }
        m_directionalLightParams.starsIntensity = 1.f - SR_MATH_NS::Curve::SmoothStep(-0.12f, 0.05f, emitterHeight);

        ApplyOvercast();
    }

    float_t LightSystem::GetOvercast() const {
        auto&& pClouds = m_renderScene ? m_renderScene->GetVolumetricClouds() : nullptr;
        return pClouds ? SR_CLAMP01(pClouds->GetOvercast()) : 0.f;
    }

    void LightSystem::ApplyOvercast() {
        const float_t overcast = GetOvercast();
        m_appliedOvercast = overcast;
        if (overcast <= 0.f) {
            return;
        }

        /// Сплошные облака рассеивают прямой свет: светила почти не дают направленного света и теней,
        /// окружение остается основным освещением, но теряет цвет неба
        const float_t directScale = 1.f - 0.85f * overcast;

        auto&& primary = m_directionalLightParams;
        primary.intensity *= directScale;
        primary.diskIntensity *= 1.f - overcast;
        primary.shadowStrength *= 1.f - overcast;
        primary.starsIntensity *= 1.f - overcast;

        auto&& desaturate = [overcast](const SR_MATH_NS::FColor& color) {
            const float_t luminance = color.x * 0.2126f + color.y * 0.7152f + color.z * 0.0722f;
            return SR_MATH_NS::Mix(color, SR_MATH_NS::FColor(luminance), 0.8f * overcast) * (1.f - 0.3f * overcast);
        };

        primary.skyColor = desaturate(primary.skyColor);
        primary.groundColor = desaturate(primary.groundColor);

        m_secondaryDirectionalLightParams.intensity *= directScale;
        m_secondaryDirectionalLightParams.diskIntensity *= 1.f - overcast;
    }

    void LightSystem::UseSkyUniforms(SR_GTYPES_NS::Shader& shader) const {
        auto&& makeDiskParams = [](const DirectionalLightParams& params, float_t stars) {
            const float_t radius = SR_MATH_NS::Max(params.angularDiameter, 0.01f) * 0.5f * static_cast<float_t>(SR_PI) / 180.f;
            return SR_MATH_NS::FVector4(
                std::cos(radius),
                params.diskIntensity,
                static_cast<float_t>(SR_UTILS_NS::EnumReflector::AsInt(params.shading)),
                stars
            );
        };

        auto&& primary = m_directionalLightParams;
        auto&& secondary = m_secondaryDirectionalLightParams;

        shader.SetVec3(SHADER_SECONDARY_LIGHT_DIRECTION, secondary.direction);
        shader.SetVec3(SHADER_PRIMARY_SKY_ILLUMINANCE, primary.skyIlluminance.RGB());
        shader.SetVec3(SHADER_SECONDARY_SKY_ILLUMINANCE, secondary.skyIlluminance.RGB());
        shader.SetVec3(SHADER_PRIMARY_DISK_COLOR, primary.diskColor.RGB());
        shader.SetVec3(SHADER_SECONDARY_DISK_COLOR, secondary.diskColor.RGB());
        shader.SetVec4(SHADER_PRIMARY_DISK_PARAMS, makeDiskParams(primary, primary.starsIntensity));
        shader.SetVec4(SHADER_SECONDARY_DISK_PARAMS, makeDiskParams(secondary, primary.starsIntensity));

        /// Небо рисуется и SkyboxPass, и проходом мешей (SkyboxComponent): uniform'ы неба нужны во всех проходах
        if (m_renderScene) {
            shader.SetVec4(SHADER_SKY_ROTATION, m_renderScene->GetSkyRotation());
            m_renderScene->GetSkyBodies().UseUniforms(shader);
            m_renderScene->GetSkyBodies().UseAtmosphereUniforms(shader);
        }
    }
}
