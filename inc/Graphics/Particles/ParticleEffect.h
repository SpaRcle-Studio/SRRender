//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_EFFECT_H
#define SR_ENGINE_GRAPHICS_PARTICLE_EFFECT_H

#include <Graphics/Particles/ParticleModules.h>

#include <Utils/Resources/DataAsset.h>

namespace SR_GRAPH_NS {
    /// Описание одного эмиттера. Эффект из нескольких эмиттеров (пламя, искры, дым) — иерархия объектов
    /// с ParticleSystem на каждом: у каждого эмиттера свой материал и своя отрисовка.
    /// @dontScript
    class SR_GRAPHICS_DLL_API ParticleEffect final : public SR_UTILS_NS::AssetData {
        SR_CLASS()
        using Super = SR_UTILS_NS::AssetData;
    public:
        using Ptr = SR_HTYPES_NS::SharedPtr<ParticleEffect>;

    public:
        /// @property
        ParticleMainModule main;
        /// @property
        ParticleEmissionModule emission;
        /// @property
        ParticleShapeModule shape;
        /// @property
        ParticleVelocityOverLifetimeModule velocityOverLifetime;
        /// @property
        ParticleLimitVelocityModule limitVelocityOverLifetime;
        /// @property
        ParticleInheritVelocityModule inheritVelocity;
        /// @property
        ParticleForceOverLifetimeModule forceOverLifetime;
        /// @property
        ParticleExternalForcesModule externalForces;
        /// @property
        ParticleColorOverLifetimeModule colorOverLifetime;
        /// @property
        ParticleSizeOverLifetimeModule sizeOverLifetime;
        /// @property
        ParticleRotationOverLifetimeModule rotationOverLifetime;
        /// @property
        ParticleRotationBySpeedModule rotationBySpeed;
        /// @property
        ParticleColorBySpeedModule colorBySpeed;
        /// @property
        ParticleSizeBySpeedModule sizeBySpeed;
        /// @property
        ParticleNoiseModule noise;
        /// @property
        ParticleCollisionModule collision;
        /// @property
        ParticleChainModule chain;
        /// @property
        ParticleJitterModule jitter;
        /// @property
        ParticleTextureSheetModule textureSheetAnimation;
        /// @property
        ParticleRendererModule renderer;

    };

    /// @extension(particle)
    class SR_GRAPHICS_DLL_API ParticleEffectAsset final : public SR_UTILS_NS::DataAsset {
        SR_CLASS()
        using Super = SR_UTILS_NS::DataAsset;
    public:
        using Ptr = SR_HTYPES_NS::SharedPtr<ParticleEffectAsset>;

    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_EFFECT_H
