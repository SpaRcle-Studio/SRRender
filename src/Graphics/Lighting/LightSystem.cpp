//
// Created by Monika on 22.05.2023.
//

#include <Graphics/Render/RenderScene.h>
#include <Graphics/Clouds/VolumetricClouds.h>
#include <Graphics/Lighting/LightSystem.h>
#include <Graphics/Lighting/ILightComponent.h>
#include <Graphics/Lighting/DirectionalLight.h>
#include <Graphics/Lighting/PointLight.h>
#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Types/Camera.h>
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

        for (uint32_t i = 0; i < m_localShadowsCount; ++i) {
            if (m_localShadows[i].pLight == pLightComponent) {
                ClearLocalShadows();
                break;
            }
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

    void LightSystem::BeginFrame() {
        m_localLightsUsed = 0;
        m_isLocalShadowsUpdated = false;
    }

    void LightSystem::UseLocalLightUniforms(SR_GTYPES_NS::Shader& shader, const SR_GTYPES_NS::Camera* pCamera) {
        auto&& data = GetLocalLights(pCamera);

        shader.SetInt(SHADER_LOCAL_LIGHT_COUNT, static_cast<int32_t>(data.count));
        if (data.count == 0) {
            return;
        }

        shader.SetValue<false>(SHADER_LOCAL_LIGHT_POSITIONS, data.positions.data());
        shader.SetValue<false>(SHADER_LOCAL_LIGHT_COLORS, data.colors.data());
        shader.SetValue<false>(SHADER_LOCAL_LIGHT_DIRECTIONS, data.directions.data());
        shader.SetValue<false>(SHADER_LOCAL_LIGHT_PARAMS, data.params.data());
        shader.SetValue<false>(SHADER_LOCAL_LIGHT_SHADOWS, data.shadows.data());

        if (m_localShadowsCount > 0) {
            UseLocalShadowUniforms(shader);
        }
    }

    void LightSystem::UseLocalShadowUniforms(SR_GTYPES_NS::Shader& shader) const {
        shader.SetValue<false>(SHADER_LOCAL_SHADOW_MATRICES, m_localShadowMatrices.data());
    }

    const LightSystem::LocalLightsData& LightSystem::GetLocalLights(const SR_GTYPES_NS::Camera* pCamera) {
        for (uint32_t i = 0; i < m_localLightsUsed; ++i) {
            if (m_localLights[i].pCamera == pCamera) {
                return m_localLights[i];
            }
        }

        if (m_localLightsUsed == m_localLights.size()) {
            m_localLights.emplace_back();
        }

        auto&& data = m_localLights[m_localLightsUsed];
        ++m_localLightsUsed;

        data.pCamera = pCamera;
        BuildLocalLights(data);

        return data;
    }

    void LightSystem::BuildLocalLights(LocalLightsData& data) {
        data.count = 0;

        auto&& pointLights = m_lights[SR_UTILS_NS::EnumReflector::AsInt(LightType::Point)];
        auto&& spotLights = m_lights[SR_UTILS_NS::EnumReflector::AsInt(LightType::Spot)];
        if (pointLights.empty() && spotLights.empty()) {
            return;
        }

        SR_TRACY_ZONE;

        CollectLocalLights(data.pCamera, false);

        if (m_localLightCandidates.size() > LOCAL_LIGHTS_MAX) {
            std::sort(m_localLightCandidates.begin(), m_localLightCandidates.end(), [](const LocalLightCandidate& left, const LocalLightCandidate& right) {
                return left.importance > right.importance;
            });
        }

        const uint32_t count = SR_MIN(static_cast<uint32_t>(m_localLightCandidates.size()), LOCAL_LIGHTS_MAX);
        for (uint32_t i = 0; i < count; ++i) {
            auto&& candidate = m_localLightCandidates[i];
            auto&& params = *candidate.pParams;

            const float_t radius = params.attenuationRadius;
            const SR_MATH_NS::FColor color = params.color * candidate.fade;

            data.positions[i] = SR_MATH_NS::FVector4(params.position.x, params.position.y, params.position.z, 1.f / (radius * radius));
            data.colors[i] = SR_MATH_NS::FVector4(color.x, color.y, color.z, params.falloffExponent);
            data.directions[i] = SR_MATH_NS::FVector4(params.direction.x, params.direction.y, params.direction.z, params.spotScale);
            data.params[i] = SR_MATH_NS::FVector4(params.spotOffset, params.sourceRadius, params.specularScale, 0.f);

            if (auto&& pShadow = FindLocalShadow(candidate.pParams)) {
                data.shadows[i] = SR_MATH_NS::FVector4(static_cast<float_t>(pShadow->firstLayer), pShadow->texelScale, params.shadowSlopeBias, params.shadowBias);
            }
            else {
                data.shadows[i] = SR_MATH_NS::FVector4(-1.f, 0.f, 0.f, 0.f);
            }
        }

        data.count = count;
    }

    void LightSystem::CollectLocalLights(const SR_GTYPES_NS::Camera* pCamera, bool castShadowsOnly) {
        m_localLightCandidates.clear();

        const SR_MATH_NS::FVector3 cameraPosition = pCamera ? pCamera->GetPosition() : SR_MATH_NS::FVector3();

        auto&& addLight = [&](const ILightComponent* pLight) {
            auto&& params = static_cast<const PointLight*>(pLight)->GetLocalParams();
            if (params.color.x <= 0.f && params.color.y <= 0.f && params.color.z <= 0.f) {
                return;
            }

            if (castShadowsOnly && !params.castShadows) {
                return;
            }

            const float_t radius = params.attenuationRadius;
            const float_t distance = (params.position - cameraPosition).Length();

            float_t fade = 1.f;
            if (params.maxDrawDistance > 0.f) {
                if (distance > params.maxDrawDistance) {
                    return;
                }
                if (params.maxDistanceFadeRange > 0.f) {
                    fade = SR_CLAMP((params.maxDrawDistance - distance) / params.maxDistanceFadeRange, 0.f, 1.f);
                }
            }

            if (pCamera) {
                for (auto&& plane : pCamera->GetFrustum().planes) {
                    if (plane.Distance(params.position) < -radius) {
                        return;
                    }
                }
            }

            LocalLightCandidate candidate;
            candidate.pLight = pLight;
            candidate.pParams = &params;
            candidate.fade = fade;
            candidate.importance = radius / SR_MAX(distance - radius, 0.01f);
            m_localLightCandidates.emplace_back(candidate);
        };

        for (ILightComponent* pLight : m_lights[SR_UTILS_NS::EnumReflector::AsInt(LightType::Point)]) {
            addLight(pLight);
        }

        for (ILightComponent* pLight : m_lights[SR_UTILS_NS::EnumReflector::AsInt(LightType::Spot)]) {
            addLight(pLight);
        }
    }

    void LightSystem::SetLocalShadowsCapacity(uint32_t lights, uint32_t layers, uint32_t resolution) {
        m_localShadowLightsCapacity = SR_MIN(lights, LOCAL_SHADOW_LIGHTS_MAX);
        m_localShadowLayersCapacity = SR_MIN(layers, LOCAL_SHADOW_LAYERS_MAX);
        m_localShadowResolution = SR_MAX(resolution, 1u);
        ClearLocalShadows();
    }

    void LightSystem::ClearLocalShadows() {
        m_localShadowsCount = 0;
        ++m_localShadowsRevision;
    }

    const LightSystem::LocalShadow* LightSystem::FindLocalShadow(const LocalLightParams* pParams) const {
        for (uint32_t i = 0; i < m_localShadowsCount; ++i) {
            if (m_localShadows[i].pParams == pParams) {
                return &m_localShadows[i];
            }
        }
        return nullptr;
    }

    void LightSystem::UpdateLocalShadows() {
        if (m_isLocalShadowsUpdated) {
            return;
        }

        m_isLocalShadowsUpdated = true;

        if (m_localShadowLightsCapacity == 0 || m_localShadowLayersCapacity == 0) {
            if (m_localShadowsCount > 0) {
                ClearLocalShadows();
            }
            return;
        }

        auto&& pointLights = m_lights[SR_UTILS_NS::EnumReflector::AsInt(LightType::Point)];
        auto&& spotLights = m_lights[SR_UTILS_NS::EnumReflector::AsInt(LightType::Spot)];
        if (pointLights.empty() && spotLights.empty()) {
            if (m_localShadowsCount > 0) {
                ClearLocalShadows();
            }
            return;
        }

        SR_TRACY_ZONE;

        auto&& pCamera = m_renderScene ? m_renderScene->GetMainCamera() : RenderScene::CameraPtr();
        CollectLocalLights(pCamera.Get(), true);

        /// Гистерезис: смена набора слотов перезаписывает командные буферы
        for (auto&& candidate : m_localLightCandidates) {
            if (FindLocalShadow(candidate.pParams)) {
                candidate.importance *= 2.f;
            }
        }

        std::sort(m_localLightCandidates.begin(), m_localLightCandidates.end(), [](const LocalLightCandidate& left, const LocalLightCandidate& right) {
            return left.importance > right.importance;
        });

        std::array<LocalShadow, LOCAL_SHADOW_LIGHTS_MAX> selected;
        uint32_t selectedCount = 0;
        uint32_t usedLayers = 0;

        for (auto&& candidate : m_localLightCandidates) {
            if (selectedCount >= m_localShadowLightsCapacity) {
                break;
            }

            const uint32_t layersCount = candidate.pLight->GetLightType() == LightType::Point ? 6 : 1;
            if (usedLayers + layersCount > m_localShadowLayersCapacity) {
                continue;
            }

            auto&& shadow = selected[selectedCount];
            shadow.pLight = candidate.pLight;
            shadow.pParams = candidate.pParams;
            shadow.layersCount = layersCount;
            ++selectedCount;
            usedLayers += layersCount;
        }

        std::array<LocalShadow, LOCAL_SHADOW_LIGHTS_MAX> ordered;
        uint32_t orderedCount = 0;
        std::array<bool, LOCAL_SHADOW_LIGHTS_MAX> isOrdered = { };

        for (uint32_t i = 0; i < m_localShadowsCount; ++i) {
            for (uint32_t j = 0; j < selectedCount; ++j) {
                if (!isOrdered[j] && selected[j].pParams == m_localShadows[i].pParams) {
                    ordered[orderedCount++] = selected[j];
                    isOrdered[j] = true;
                    break;
                }
            }
        }

        for (uint32_t j = 0; j < selectedCount; ++j) {
            if (!isOrdered[j]) {
                ordered[orderedCount++] = selected[j];
            }
        }

        bool isChanged = orderedCount != m_localShadowsCount;
        uint32_t firstLayer = 0;
        for (uint32_t i = 0; i < orderedCount; ++i) {
            ordered[i].firstLayer = firstLayer;
            firstLayer += ordered[i].layersCount;

            if (!isChanged) {
                auto&& previous = m_localShadows[i];
                isChanged = previous.pParams != ordered[i].pParams || previous.layersCount != ordered[i].layersCount;
            }
        }

        for (uint32_t i = 0; i < orderedCount; ++i) {
            m_localShadows[i] = ordered[i];
            BuildLocalShadowMatrices(m_localShadows[i]);
        }
        m_localShadowsCount = orderedCount;

        if (isChanged) {
            ++m_localShadowsRevision;
        }
    }

    void LightSystem::BuildLocalShadowMatrices(LocalShadow& shadow) {
        auto&& params = *shadow.pParams;

        const float_t radius = params.attenuationRadius;
        const float_t resolution = static_cast<float_t>(m_localShadowResolution);
        const float_t nearPlane = SR_CLAMP(radius * 0.005f, 0.02f, 0.5f);

        auto&& pPipeline = m_renderScene ? m_renderScene->GetPipeline() : RenderScene::PipelinePtr();
        const bool isReverseDepth = pPipeline && pPipeline->IsReverseDepth();

        auto&& storeMatrix = [&](uint32_t layer, const SR_MATH_NS::Matrix4x4& matrix) {
            /// Отсечение - по обычной глубине, в шейдеры - с глубиной конвейера
            m_localShadowMatrices[layer] = isReverseDepth ? SR_MATH_NS::Matrix4x4::ReverseDepth() * matrix : matrix;
        };

        auto&& makeView = [&](const SR_MATH_NS::FVector3& direction) {
            const SR_MATH_NS::FVector3 up = SR_MATH_NS::Abs(direction.y) > 0.99f ? SR_MATH_NS::FVector3::UnitZ() : SR_MATH_NS::FVector3::Up();
            return SR_MATH_NS::Matrix4x4::LookAt(params.position, params.position + direction, up);
        };

        if (shadow.layersCount == 1) {
            const float_t cosOuter = SR_CLAMP(-params.spotOffset / SR_MAX(params.spotScale, 1e-4f), -1.f, 1.f);
            const float_t fov = SR_MIN(2.f * std::acos(cosOuter) + SR_RAD(2.f), SR_RAD(170.f));
            const SR_MATH_NS::Matrix4x4 matrix = SR_MATH_NS::Matrix4x4::Perspective(fov, 1.f, nearPlane, radius) * makeView(params.direction);

            shadow.texelScale = 2.f * std::tan(fov * 0.5f) / resolution;
            shadow.frustum = ExtractFrustum(matrix);
            storeMatrix(shadow.firstLayer, matrix);
            return;
        }

        /// Грань выбирает шейдер по наибольшей оси направления от источника, порядок слоев: +X, -X, +Y, -Y, +Z, -Z.
        /// Угол граней чуть больше 90 градусов, чтобы фильтр PCF у стыка не выходил за карту
        static const SR_MATH_NS::FVector3 faceDirections[6] = {
            SR_MATH_NS::FVector3(1.f, 0.f, 0.f), SR_MATH_NS::FVector3(-1.f, 0.f, 0.f),
            SR_MATH_NS::FVector3(0.f, 1.f, 0.f), SR_MATH_NS::FVector3(0.f, -1.f, 0.f),
            SR_MATH_NS::FVector3(0.f, 0.f, 1.f), SR_MATH_NS::FVector3(0.f, 0.f, -1.f),
        };

        const float_t tanHalfFov = 1.f + 6.f / resolution;
        const SR_MATH_NS::Matrix4x4 projection = SR_MATH_NS::Matrix4x4::Perspective(2.f * std::atan(tanHalfFov), 1.f, nearPlane, radius);

        for (uint32_t face = 0; face < 6; ++face) {
            storeMatrix(shadow.firstLayer + face, projection * makeView(faceDirections[face]));
        }

        shadow.texelScale = 2.f * tanHalfFov / resolution;
        shadow.frustum = ExtractFrustum(
            SR_MATH_NS::Matrix4x4::Ortho(-radius, radius, radius, -radius, -radius, radius) *
            SR_MATH_NS::Matrix4x4::LookAt(params.position, params.position + SR_MATH_NS::FVector3::UnitZ(), SR_MATH_NS::FVector3::Up())
        );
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
