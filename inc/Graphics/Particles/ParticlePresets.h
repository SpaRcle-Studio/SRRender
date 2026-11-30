//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_PRESETS_H
#define SR_ENGINE_GRAPHICS_PARTICLE_PRESETS_H

#include <Graphics/stdInclude.h>

#include <Utils/ECS/GameObject.h>
#include <Utils/Common/Enumerations.h>

namespace SR_GRAPH_NS {
    class ParticleEffect;

    SR_ENUM_NS_CLASS_T(ParticlePreset, uint8_t,
        Fire, Smoke, Sparks, Explosion, DustMotes, Rain, Snow, Electricity
    )

    /// Готовые эффекты для старта: обычные объекты с ParticleSystem, после создания настраиваются как угодно.
    class SR_GRAPHICS_DLL_API ParticlePresets final {
    public:
        ParticlePresets() = delete;

    public:
        /// Ставит эмиттеры пресета на объект, дополнительные эмиттеры — дочерними объектами.
        /// Объект уже должен быть в сцене.
        static void Build(const SR_UTILS_NS::GameObject::Ptr& pRoot, ParticlePreset preset);

    private:
        static ParticleEffect* AddEmitter(const SR_UTILS_NS::GameObject::Ptr& pGameObject, bool additive, float_t emission, float_t noiseStrength, float_t noiseScale = 3.f);
        static SR_UTILS_NS::GameObject::Ptr AddChildObject(const SR_UTILS_NS::GameObject::Ptr& pParent, SR_UTILS_NS::StringAtom name, const SR_MATH_NS::FVector3& position);

        static void SetupFlame(ParticleEffect& effect);
        static void SetupEmbers(ParticleEffect& effect);
        static void SetupSmoke(ParticleEffect& effect, float_t scale);
        static void SetupSparks(ParticleEffect& effect);
        static void SetupFireball(ParticleEffect& effect);
        static void SetupDebris(ParticleEffect& effect);
        static void SetupExplosionSmoke(ParticleEffect& effect);
        static void SetupDustMotes(ParticleEffect& effect);
        static void SetupRain(ParticleEffect& effect);
        static void SetupSnow(ParticleEffect& effect);
        static void SetupElectricCore(ParticleEffect& effect);
        static void SetupElectricGlow(ParticleEffect& effect);
        static void SetupElectricBolts(ParticleEffect& effect);
        static void SetupElectricStatic(ParticleEffect& effect);
        static void SetupElectricSparks(ParticleEffect& effect);

    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_PRESETS_H
