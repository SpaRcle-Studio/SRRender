//
// Created by Monika on 13.09.2025.
//

#ifndef SR_ENGINE_RENDER_LIGHT_TYPE_H
#define SR_ENGINE_RENDER_LIGHT_TYPE_H

#include <Graphics/stdInclude.h>

#include <Utils/Common/Enumerations.h>
#include <Utils/Math/Vector3.h>

namespace SR_GRAPH_NS {
    SR_ENUM_NS_CLASS_T(LightType, uint8_t,
        Directional, Point, Spot, Area, Probe
    )

    SR_ENUM_NS_CLASS_T(ShadowType, uint8_t,
        Soft, Hard
    )

    SR_ENUM_NS_CLASS_T(CelestialBodyShading, uint8_t,
        Emission, ReflectLight
    )

    SR_ENUM_NS_CLASS_T(LightUnits, uint8_t,
        Candelas, Lumens
    )

    /// Освещенность от источника - intensity / d^2 в единицах освещенности направленного света (SUN_INTENSITY)
    struct LocalLightParams {
        SR_MATH_NS::FVector3 position;
        SR_MATH_NS::FVector3 direction;
        /// rgb - цвет, умноженный на силу света в канделах
        SR_MATH_NS::FColor color;
        float_t attenuationRadius = 10.f;
        /// 0 - обратные квадраты с окном по радиусу
        float_t falloffExponent = 0.f;
        /// конус: saturate(cos * spotScale + spotOffset)^2, у точечного scale 0 и offset 1
        float_t spotScale = 0.f;
        float_t spotOffset = 1.f;
        float_t sourceRadius = 0.f;
        float_t specularScale = 1.f;
        float_t maxDrawDistance = 0.f;
        float_t maxDistanceFadeRange = 0.f;
        float_t shadowBias = 0.5f;
        float_t shadowSlopeBias = 0.5f;
        bool castShadows = true;
    };

    struct DirectionalLightParams {
        SR_MATH_NS::FVector3 direction;
        SR_MATH_NS::FColor lightColor;
        SR_MATH_NS::FColor skyColor;
        SR_MATH_NS::FColor groundColor;
        float_t intensity = 1.f;
        float_t ambientIntensity = 1.f;
        float_t shadowStrength = 0.9f;

        /// параметры диска на небе (солнце / луна)
        SR_MATH_NS::FColor diskColor;
        /// освещенность за пределами атмосферы, ослабление считается в шейдере неба
        SR_MATH_NS::FColor skyIlluminance;
        float_t diskIntensity = 0.f;
        float_t angularDiameter = 0.53f;
        CelestialBodyShading shading = CelestialBodyShading::Emission;
        float_t starsIntensity = 0.f;
        float_t environmentWeight = 1.f;
    };
}

#endif //SR_ENGINE_RENDER_LIGHT_TYPE_H
