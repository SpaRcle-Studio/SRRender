//
// Created by Nikita on 13.12.2020.
//

#ifndef SR_ENGINE_POINTLIGHT_H
#define SR_ENGINE_POINTLIGHT_H

#include <Graphics/Lighting/ILightComponent.h>

namespace SR_GRAPH_NS {
    class SR_GRAPHICS_DLL_API PointLight : public ILightComponent {
        using Super = ILightComponent;
        SR_CLASS()
    public:
        PointLight();

    public:
        SR_NODISCARD LightType GetLightType() const override { return LightType::Point; };

        SR_NODISCARD const LocalLightParams& GetLocalParams() const noexcept { return m_localParams; }

        void UpdateLightParamsImpl() override;

    protected:
        /// Телесный угол, на который распределяется световой поток (Lumens -> Candelas)
        SR_NODISCARD virtual float_t GetLumensSolidAngle() const;

    protected:
        /// @property @onChanged(UpdateLightParams)
        LightUnits m_intensityUnits = LightUnits::Candelas;
        /// @property @onChanged(UpdateLightParams) @drag(0.1f) @tooltip(Light influence ends at this distance (meters))
        float_t m_attenuationRadius = 10.f;
        /// @property @onChanged(UpdateLightParams) @drag(0.01f) @tooltip(Radius of the light sphere (meters): widens specular highlights)
        float_t m_sourceRadius = 0.f;
        /// @property @onChanged(UpdateLightParams) @tooltip(Physically based inverse squared falloff. Off - falloff by exponent, intensity is not divided by distance)
        bool m_useInverseSquaredFalloff = true;
        /// @property @onChanged(UpdateLightParams) @drag(0.1f) @tooltip(Falloff curve without inverse squared falloff)
        float_t m_lightFalloffExponent = 8.f;
        /// @property @onChanged(UpdateLightParams) @drag(0.01f)
        float_t m_specularScale = 1.f;
        /// @property @onChanged(UpdateLightParams) @group(Shadows)
        bool m_castShadows = true;
        /// @property @onChanged(UpdateLightParams) @group(Shadows) @drag(0.01f)
        float_t m_shadowBias = 0.5f;
        /// @property @onChanged(UpdateLightParams) @group(Shadows) @drag(0.01f)
        float_t m_shadowSlopeBias = 0.5f;
        /// @property @onChanged(UpdateLightParams) @group(Distance) @drag(0.1f) @tooltip(The light is not rendered farther from the camera (meters), 0 - always)
        float_t m_maxDrawDistance = 0.f;
        /// @property @onChanged(UpdateLightParams) @group(Distance) @drag(0.1f) @tooltip(Fade out distance before max draw distance (meters))
        float_t m_maxDistanceFadeRange = 0.f;

    protected:
        LocalLightParams m_localParams;

    };
}

#endif //SR_ENGINE_POINTLIGHT_H
