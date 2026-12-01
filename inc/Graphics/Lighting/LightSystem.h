//
// Created by Monika on 22.05.2023.
//

#ifndef SR_ENGINE_LIGHTSYSTEM_H
#define SR_ENGINE_LIGHTSYSTEM_H

#include <Graphics/Lighting/LightType.h>

#include <Utils/Math/Vector3.h>
#include <Utils/Types/RefObject.h>

#include <Enum/LightType.hpp>

namespace SR_GTYPES_NS {
    class Shader;
}

namespace SR_GRAPH_NS {
    class RenderScene;
    class ILightComponent;

    class LightSystem : SR_UTILS_NS::NonCopyable {
        using Super = SR_UTILS_NS::NonCopyable;
    public:
        using RenderScenePtr = SR_HTYPES_NS::Ref<SR_GRAPH_NS::RenderScene>;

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

    private:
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

    };
}

#endif //SR_ENGINE_LIGHTSYSTEM_H
