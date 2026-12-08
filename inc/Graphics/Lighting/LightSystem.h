//
// Created by Monika on 22.05.2023.
//

#ifndef SR_ENGINE_LIGHTSYSTEM_H
#define SR_ENGINE_LIGHTSYSTEM_H

#include <Graphics/Lighting/LightType.h>
#include <Graphics/Utils/Frustum.h>

#include <Utils/Math/Matrix4x4.h>
#include <Utils/Math/Vector3.h>
#include <Utils/Math/Vector4.h>
#include <Utils/Types/RefObject.h>

#include <Enum/LightType.hpp>

namespace SR_GTYPES_NS {
    class Shader;
    class Camera;
}

namespace SR_GRAPH_NS {
    class RenderScene;
    class ILightComponent;

    class LightSystem : SR_UTILS_NS::NonCopyable {
        using Super = SR_UTILS_NS::NonCopyable;
    public:
        using RenderScenePtr = SR_HTYPES_NS::Ref<SR_GRAPH_NS::RenderScene>;

        /// Размер массивов LOCAL_LIGHT_* (ShaderVariables.cpp, Common/local-lights.srsl)
        static constexpr uint32_t LOCAL_LIGHTS_MAX = 32;
        /// Размер LOCAL_SHADOW_MATRICES: слоев теней локальных источников
        static constexpr uint32_t LOCAL_SHADOW_LAYERS_MAX = 48;
        static constexpr uint32_t LOCAL_SHADOW_LIGHTS_MAX = 8;

        /// Источник с тенью: точечный занимает 6 слоев (грани куба), прожектор - 1
        struct LocalShadow {
            const ILightComponent* pLight = nullptr;
            const LocalLightParams* pParams = nullptr;
            uint32_t firstLayer = 0;
            uint32_t layersCount = 0;
            float_t texelScale = 0.f;
            /// отсечение отбрасывающих тень объектов, обычная глубина
            Frustum frustum;
        };

        explicit LightSystem(RenderScenePtr pRenderScene);
        ~LightSystem() override;

        void Register(ILightComponent* pLightComponent);
        void Remove(ILightComponent* pLightComponent);
        void OnLightChanged(ILightComponent* pLightComponent);

        SR_NODISCARD const DirectionalLightParams& GetDirectionalLightParams() const noexcept;
        SR_NODISCARD const DirectionalLightParams& GetSecondaryDirectionalLightParams() const noexcept;
        SR_NODISCARD bool HasSecondaryDirectionalLight() const noexcept { return m_hasSecondaryDirectionalLight; }

        /// параметры неба: второй источник, диски светил, звезды
        void UseSkyUniforms(SR_GTYPES_NS::Shader& shader) const;

        /// Верх под наблюдателем (SR_UTILS_NS::WorldShape), от него считается высота светил.
        /// Заметный поворот (или forceUpdate) пересчитывает направленные источники.
        void SetObserverUp(const SR_MATH_NS::FVector3& up, bool forceUpdate);
        SR_NODISCARD const SR_MATH_NS::FVector3& GetObserverUp() const noexcept { return m_observerUp; }

        void BeginFrame();
        /// Точечные и прожекторные источники, видимые камерой: до LOCAL_LIGHTS_MAX самых заметных
        void UseLocalLightUniforms(SR_GTYPES_NS::Shader& shader, const SR_GTYPES_NS::Camera* pCamera);

        /// Задает проход теней локальных источников (LocalShadowMapPass), 0 источников - тени выключены
        void SetLocalShadowsCapacity(uint32_t lights, uint32_t layers, uint32_t resolution);
        /// Раз в кадр до отсечения и записи команд: слоты теней самым заметным для главной камеры источникам
        void UpdateLocalShadows();
        SR_NODISCARD uint32_t GetLocalShadowsCount() const noexcept { return m_localShadowsCount; }
        SR_NODISCARD const LocalShadow& GetLocalShadow(uint32_t index) const { return m_localShadows[index]; }
        /// Меняется при смене набора источников с тенью или их слоев - нужна перезапись командных буферов
        SR_NODISCARD uint64_t GetLocalShadowsRevision() const noexcept { return m_localShadowsRevision; }
        void UseLocalShadowUniforms(SR_GTYPES_NS::Shader& shader) const;

    private:
        struct LocalLightsData {
            const SR_GTYPES_NS::Camera* pCamera = nullptr;
            uint32_t count = 0;
            std::array<SR_MATH_NS::FVector4, LOCAL_LIGHTS_MAX> positions;
            std::array<SR_MATH_NS::FVector4, LOCAL_LIGHTS_MAX> colors;
            std::array<SR_MATH_NS::FVector4, LOCAL_LIGHTS_MAX> directions;
            std::array<SR_MATH_NS::FVector4, LOCAL_LIGHTS_MAX> params;
            std::array<SR_MATH_NS::FVector4, LOCAL_LIGHTS_MAX> shadows;
        };

        struct LocalLightCandidate {
            const ILightComponent* pLight = nullptr;
            const LocalLightParams* pParams = nullptr;
            float_t fade = 1.f;
            float_t importance = 0.f;
        };

        SR_NODISCARD const LocalLightsData& GetLocalLights(const SR_GTYPES_NS::Camera* pCamera);
        void BuildLocalLights(LocalLightsData& data);
        void CollectLocalLights(const SR_GTYPES_NS::Camera* pCamera, bool castShadowsOnly);
        SR_NODISCARD const LocalShadow* FindLocalShadow(const LocalLightParams* pParams) const;
        void BuildLocalShadowMatrices(LocalShadow& shadow);
        void ClearLocalShadows();
        void UpdateDirectionalLights();
        /// Сплошная облачность над наблюдателем (VolumetricClouds::overcast)
        void ApplyOvercast();
        SR_NODISCARD float_t GetOvercast() const;

    public:
        RenderScenePtr m_renderScene;

        std::array<SR_UTILS_NS::Set<ILightComponent*>, SR_UTILS_NS::EnumTraits<LightType>::NumItems> m_lights;

    private:
        DirectionalLightParams m_directionalLightParams;
        DirectionalLightParams m_secondaryDirectionalLightParams;
        float_t m_appliedOvercast = 0.f;
        bool m_hasSecondaryDirectionalLight = false;
        SR_MATH_NS::FVector3 m_observerUp = SR_MATH_NS::FVector3::Up();

        SR_UTILS_NS::Vector<LocalLightsData> m_localLights;
        uint32_t m_localLightsUsed = 0;
        SR_UTILS_NS::Vector<LocalLightCandidate> m_localLightCandidates;

        std::array<LocalShadow, LOCAL_SHADOW_LIGHTS_MAX> m_localShadows;
        uint32_t m_localShadowsCount = 0;
        std::array<SR_MATH_NS::Matrix4x4, LOCAL_SHADOW_LAYERS_MAX> m_localShadowMatrices;
        uint32_t m_localShadowLightsCapacity = 0;
        uint32_t m_localShadowLayersCapacity = 0;
        uint32_t m_localShadowResolution = 0;
        uint64_t m_localShadowsRevision = 0;
        bool m_isLocalShadowsUpdated = false;

    };
}

#endif //SR_ENGINE_LIGHTSYSTEM_H
