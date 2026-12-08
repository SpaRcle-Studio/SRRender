//
// Created by Nikita on 13.12.2020.
//

#ifndef SR_ENGINE_SPOTLIGHT_H
#define SR_ENGINE_SPOTLIGHT_H

#include <Graphics/Lighting/PointLight.h>

namespace SR_GRAPH_NS {
    class SR_GRAPHICS_DLL_API SpotLight : public PointLight {
        using Super = PointLight;
        SR_CLASS()
    public:
        SR_NODISCARD LightType GetLightType() const override { return LightType::Spot; };

        void UpdateLightParamsImpl() override;

    protected:
        SR_NODISCARD float_t GetLumensSolidAngle() const override;

    protected:
        /// @property @onChanged(UpdateLightParams) @drag(0.1f) @tooltip(Half angle of the full intensity cone (degrees))
        float_t m_innerConeAngle = 0.f;
        /// @property @onChanged(UpdateLightParams) @drag(0.1f) @tooltip(Half angle of the cone (degrees), up to 80)
        float_t m_outerConeAngle = 44.f;

    };
}

#endif //SR_ENGINE_SPOTLIGHT_H
