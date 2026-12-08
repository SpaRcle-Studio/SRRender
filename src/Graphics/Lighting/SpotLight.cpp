//
// Created by Nikita on 13.12.2020.
//

#include <Graphics/Lighting/SpotLight.h>

#include <Codegen/SpotLight.generated.hpp>

namespace SR_GRAPH_NS {
    float_t SpotLight::GetLumensSolidAngle() const {
        const float_t outerConeAngle = SR_CLAMP(m_outerConeAngle, 1.f, 80.f);
        return 2.f * static_cast<float_t>(SR_PI) * (1.f - std::cos(SR_RAD(outerConeAngle)));
    }

    void SpotLight::UpdateLightParamsImpl() {
        Super::UpdateLightParamsImpl();

        const float_t outerConeAngle = SR_CLAMP(m_outerConeAngle, 1.f, 80.f);
        const float_t innerConeAngle = SR_CLAMP(m_innerConeAngle, 0.f, outerConeAngle);

        const float_t cosOuter = std::cos(SR_RAD(outerConeAngle));
        const float_t cosInner = std::cos(SR_RAD(innerConeAngle));

        m_localParams.spotScale = 1.f / SR_MAX(cosInner - cosOuter, 1e-4f);
        m_localParams.spotOffset = -cosOuter * m_localParams.spotScale;
    }
}
