//
// Created by Monika on 29.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_SKY_BODIES_H
#define SR_ENGINE_GRAPHICS_SKY_BODIES_H

#include <Graphics/stdInclude.h>

#include <Utils/Math/Vector4.h>

namespace SR_WORLD_NS {
    class Scene;
}

namespace SR_UTILS_NS {
    class CelestialBody;
}

namespace SR_GTYPES_NS {
    class Shader;
}

namespace SR_GRAPH_NS {
    /// Дальние небесные тела (SR_UTILS_NS::CelestialBody с drawInSky) для неба: раз в кадр собирает до SKY_BODIES_MAX
    /// самых заметных тел в массивы uniform'ов. Рисует их skybox - диском или точкой, если диск меньше пикселя.
    /// Атмосфера (ATMOSPHERE_*) и вид опорного тела из космоса (SKY_REFERENCE_BODY) - от опорного тела CelestialSystem,
    /// без системы - земная атмосфера по умолчанию
    class SR_GRAPHICS_DLL_API SkyBodies final {
    public:
        /// Совпадает с размером массивов SKY_BODY_* в ShaderVariables.cpp
        static constexpr uint32_t SKY_BODIES_MAX = 16;

    public:
        /// cameraFar - дальняя плоскость главной камеры (0 - нет камеры): ближе неё опорное тело рисует его геометрия
        void Update(const SR_WORLD_NS::Scene* pScene, float_t cameraFar);
        void UseUniforms(SR_GTYPES_NS::Shader& shader) const;
        /// Всем шейдерам с атмосферой (небо, туман, облака)
        void UseAtmosphereUniforms(SR_GTYPES_NS::Shader& shader) const;

    private:
        void UpdateReference(const SR_UTILS_NS::CelestialBody* pReference, float_t cameraFar);

        /// Цвет ободка атмосферы тела издали (rgb) и его толщина в радиусах тела (w)
        SR_NODISCARD static SR_MATH_NS::FVector4 GetAtmosphereRim(const SR_UTILS_NS::CelestialBody* pBody);

    private:
        std::array<SR_MATH_NS::FVector4, SKY_BODIES_MAX> m_directions;
        std::array<SR_MATH_NS::FVector4, SKY_BODIES_MAX> m_stars;
        std::array<SR_MATH_NS::FVector4, SKY_BODIES_MAX> m_colors;
        std::array<SR_MATH_NS::FVector4, SKY_BODIES_MAX> m_atmospheres;
        std::array<float_t, SKY_BODIES_MAX> m_weights;
        uint32_t m_count = 0;

        /// density, высота однородной атмосферы, дымка, w: 1 - задано, 2 - открытый космос (у опорного тела нет поверхности),
        /// 0 - нет системы (шейдер считает атмосферу моделью по умолчанию)
        SR_MATH_NS::FVector4 m_atmosphereParams;
        SR_MATH_NS::FVector4 m_atmosphereColor;
        /// цвет опорного тела издали (rgb), полосы (w)
        SR_MATH_NS::FVector4 m_referenceBody;
        /// видимость сферы опорного тела на небе: 0, когда весь видимый диск тела ближе дальней плоскости
        float_t m_referenceVisibility = 1.f;

    };
}

#endif //SR_ENGINE_GRAPHICS_SKY_BODIES_H
