//
// Created by Monika on 06.10.2026.
//

#ifndef SR_ENGINE_GRAPHICS_VOLUMETRIC_FOG_H
#define SR_ENGINE_GRAPHICS_VOLUMETRIC_FOG_H

#include <Graphics/stdInclude.h>

#include <Utils/ECS/Component.h>
#include <Utils/Math/Vector2.h>
#include <Utils/Math/Vector4.h>

namespace SR_GTYPES_NS {
    class Shader;
}

namespace SR_GRAPH_NS {
    class RenderScene;

    /// Глобальный высотный туман с объемными лучами от солнца/луны.
    /// Рендерится только при наличии активного компонента на сцене.
    /// @displayName(Volumetric Fog) @category(Render)
    class SR_GRAPHICS_DLL_API VolumetricFog : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;
        using RenderScenePtr = SR_HTYPES_NS::Ref<RenderScene>;
    public:
        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }
        SR_NODISCARD bool IsUpdatable() const noexcept override { return false; }

        void OnEnable() override;
        void OnDisable() override;
        void OnDestroy() override;

        void UseUniforms(SR_GTYPES_NS::Shader& shader) const;
        /// Тумана на сцене нет: обнуляет плотности, оставшиеся в шейдере от прежнего компонента
        static void UseDisabledUniforms(SR_GTYPES_NS::Shader& shader);

    private:
        void RegisterFog();
        void UnregisterFog();

        SR_NODISCARD RenderScenePtr TryGetRenderScene() const;

    private:
        /// @property @group(Density) @drag(0.01f) @tooltip(Density multiplier. 1 = 0.005 per meter at base height)
        float_t m_density = 1.f;
        /// @property @group(Density)
        float_t m_baseHeight = 0.f;
        /// @property @group(Density) @drag(0.1f) @tooltip(Fog layer height multiplier. 1 = density halves every ~9 m above base height, 100 = every ~870 m)
        float_t m_heightScale = 1.f;
        /// @property @group(Density)
        float_t m_maxDistance = 300.f;
        /// @property @group(Density)
        float_t m_startDistance = 0.f;

        /// @property @group(Color)
        SR_MATH_NS::FColor m_albedo = SR_MATH_NS::FColor(0.9f, 0.92f, 0.95f, 1.f);
        /// @property @group(Color)
        float_t m_ambientStrength = 1.f;
        /// @property @group(Color)
        float_t m_skyColorInfluence = 0.7f;

        /// @property @group(Lighting)
        float_t m_anisotropy = 0.6f;
        /// @property @group(Lighting)
        float_t m_lightShaftsIntensity = 1.f;
        /// @property @group(Lighting)
        bool m_shadows = true;

        /// @property @group(Noise)
        float_t m_noiseStrength = 0.5f;
        /// @property @group(Noise)
        float_t m_noiseScale = 0.05f;
        /// @property @group(Noise) @drag(0.01f) @tooltip(Fog speed as a share of the wind speed. See WorldWind)
        float_t m_windScale = 0.3f;

        /// @property @group(Quality)
        uint32_t m_steps = 24;
        /// @property @group(Quality) @drag(0.05f) @tooltip(Placement of the steps along the ray. 1 = even, higher - denser near the camera: sharper light shafts when Max Distance is far beyond the shadow distance)
        float_t m_stepDistribution = 1.f;

        /// @property @group(AerialPerspective) @drag(0.05f) @tooltip(Air between the camera and distant surfaces, same model as the sky. 1 = Earth air, 0 = off)
        float_t m_airDensity = 0.f;
        /// @property @group(AerialPerspective) @drag(0.05f) @tooltip(Air layer height multiplier: 1 = Earth, 8 km Rayleigh and 1.2 km Mie. Lower - haze stays closer to the ground)
        float_t m_airHeightScale = 1.f;

        bool m_isRegistered = false;
        mutable RenderScenePtr m_renderScene;

    };
}

#endif //SR_ENGINE_GRAPHICS_VOLUMETRIC_FOG_H
