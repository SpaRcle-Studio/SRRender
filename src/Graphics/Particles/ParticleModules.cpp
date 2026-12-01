//
// Created by Monika on 30.11.2026.
//

#include <Graphics/Particles/ParticleModules.h>

#include <Codegen/ParticleModules.generated.hpp>

namespace SR_GRAPH_NS {
    ParticleMainModule::ParticleMainModule()
        : startDelay(0.f)
        , startLifetime(5.f)
        , startSpeed(5.f)
        , startSize(1.f)
        , startSizeY(1.f)
        , startSizeZ(1.f)
        , startRotation(0.f)
        , startRotationX(0.f)
        , startRotationZ(0.f)
        , startColor(SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f))
    { }

    ParticleEmissionModule::ParticleEmissionModule()
        : rateOverTime(10.f)
        , rateOverDistance(0.f)
    { }

    bool ParticleShapeModule::HasRadius() const noexcept {
        switch (shapeType) {
            case ParticleShapeType::Sphere:
            case ParticleShapeType::Hemisphere:
            case ParticleShapeType::Cone:
            case ParticleShapeType::Circle:
            case ParticleShapeType::Edge:
                return true;
            default:
                return false;
        }
    }

    bool ParticleShapeModule::HasArc() const noexcept {
        return shapeType == ParticleShapeType::Cone || shapeType == ParticleShapeType::Circle;
    }

    ParticleLimitVelocityModule::ParticleLimitVelocityModule()
        : speed(1.f)
        , drag(0.f)
    { }

    ParticleColorOverLifetimeModule::ParticleColorOverLifetimeModule() {
        ParticleGradient gradient;
        gradient.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        gradient.keys.emplace_back(1.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.f));
        color = ParticleMinMaxGradient(gradient);
    }

    ParticleSizeOverLifetimeModule::ParticleSizeOverLifetimeModule()
        : size(ParticleCurve::Linear(1.f, 0.f), 1.f)
        , sizeY(ParticleCurve::Linear(1.f, 0.f), 1.f)
        , sizeZ(ParticleCurve::Linear(1.f, 0.f), 1.f)
    { }

    ParticleRotationOverLifetimeModule::ParticleRotationOverLifetimeModule()
        : angularVelocity(45.f)
        , angularVelocityX(0.f)
        , angularVelocityZ(0.f)
    { }

    ParticleRotationBySpeedModule::ParticleRotationBySpeedModule()
        : angularVelocity(ParticleCurve::Linear(0.f, 1.f), 180.f)
    { }

    ParticleInheritVelocityModule::ParticleInheritVelocityModule()
        : multiplier(1.f)
    { }

    ParticleColorBySpeedModule::ParticleColorBySpeedModule() {
        ParticleGradient gradient;
        gradient.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        gradient.keys.emplace_back(1.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        color = ParticleMinMaxGradient(gradient);
    }

    ParticleSizeBySpeedModule::ParticleSizeBySpeedModule()
        : size(ParticleCurve::Linear(1.f, 1.f), 1.f)
    { }

    ParticleNoiseModule::ParticleNoiseModule()
        : strength(1.f)
        , strengthY(1.f)
        , strengthZ(1.f)
    { }

    ParticleChainModule::ParticleChainModule()
        : length(2.f, 4.f)
    { }

    ParticleJitterModule::ParticleJitterModule()
        : amplitude(0.1f)
    { }

    ParticleRendererModule::ParticleRendererModule()
        : ribbonWidthOverTrail(1.f)
    { }

    ParticleTextureSheetModule::ParticleTextureSheetModule()
        : frameOverTime(ParticleCurve::Linear(0.f, 1.f), 1.f)
        , startFrame(0.f)
    { }
}
