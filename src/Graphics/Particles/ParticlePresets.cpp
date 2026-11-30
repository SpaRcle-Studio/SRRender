//
// Created by Monika on 30.11.2026.
//

#include <Graphics/Particles/ParticlePresets.h>
#include <Graphics/Particles/ParticleSystem.h>
#include <Graphics/Particles/ParticleEffect.h>
#include <Graphics/Material/Material.h>

#include <Utils/ECS/Transform.h>

namespace SR_GRAPH_NS {
    void ParticlePresets::Build(const SR_UTILS_NS::GameObject::Ptr& pRoot, ParticlePreset preset) {
        SR_TRACY_ZONE;

        if (!pRoot) {
            SR_ERROR("ParticlePresets::Build() : root object is null!");
            return;
        }

        switch (preset) {
            case ParticlePreset::Fire: {
                if (auto&& pFlame = AddEmitter(pRoot, true, 2.f, 0.8f)) {
                    SetupFlame(*pFlame);
                }
                if (auto&& pEmbers = AddEmitter(AddChildObject(pRoot, "Embers", SR_MATH_NS::FVector3(0.f, 0.2f, 0.f)), true, 4.f, 0.f)) {
                    SetupEmbers(*pEmbers);
                }
                if (auto&& pSmoke = AddEmitter(AddChildObject(pRoot, "Smoke", SR_MATH_NS::FVector3(0.f, 1.2f, 0.f)), false, 1.f, 0.6f)) {
                    SetupSmoke(*pSmoke, 0.6f);
                }
                break;
            }
            case ParticlePreset::Smoke: {
                if (auto&& pSmoke = AddEmitter(pRoot, false, 1.f, 0.6f)) {
                    SetupSmoke(*pSmoke, 1.f);
                }
                break;
            }
            case ParticlePreset::Sparks: {
                if (auto&& pSparks = AddEmitter(pRoot, true, 4.f, 0.f)) {
                    SetupSparks(*pSparks);
                }
                break;
            }
            case ParticlePreset::Explosion: {
                if (auto&& pFireball = AddEmitter(pRoot, true, 3.f, 0.7f)) {
                    SetupFireball(*pFireball);
                }
                if (auto&& pDebris = AddEmitter(AddChildObject(pRoot, "Debris", SR_MATH_NS::FVector3(0.f, 0.f, 0.f)), true, 5.f, 0.f)) {
                    SetupDebris(*pDebris);
                }
                if (auto&& pSmoke = AddEmitter(AddChildObject(pRoot, "Smoke", SR_MATH_NS::FVector3(0.f, 0.f, 0.f)), false, 1.f, 0.6f)) {
                    SetupExplosionSmoke(*pSmoke);
                }
                break;
            }
            case ParticlePreset::DustMotes: {
                if (auto&& pDust = AddEmitter(pRoot, true, 1.5f, 0.f)) {
                    SetupDustMotes(*pDust);
                }
                break;
            }
            case ParticlePreset::Rain: {
                if (auto&& pRain = AddEmitter(pRoot, false, 1.f, 0.f)) {
                    SetupRain(*pRain);
                }
                break;
            }
            case ParticlePreset::Snow: {
                if (auto&& pSnow = AddEmitter(pRoot, false, 1.f, 0.f)) {
                    SetupSnow(*pSnow);
                }
                break;
            }
            default:
                SRHalt("ParticlePresets::Build() : unknown preset!");
                break;
        }
    }

    ParticleEffect* ParticlePresets::AddEmitter(const SR_UTILS_NS::GameObject::Ptr& pGameObject, bool additive, float_t emission, float_t noiseStrength) {
        if (!pGameObject) {
            return nullptr;
        }

        pGameObject->SetLayer("Particles");

        auto&& pSystem = pGameObject->AddComponent<ParticleSystem>();
        if (!pSystem) {
            return nullptr;
        }

        if (auto&& pMaterial = Material::CreateEmbedded()) {
            pMaterial->SetShader(additive ? "Engine/Shaders/Particle/particle-additive.srsl" : "Engine/Shaders/Particle/particle.srsl");
            pMaterial->SetFloat("emission", emission);
            pMaterial->SetFloat("noiseStrength", noiseStrength);
            pSystem->SetMaterial(pMaterial);
        }

        return pSystem->GetEffect();
    }

    SR_UTILS_NS::GameObject::Ptr ParticlePresets::AddChildObject(const SR_UTILS_NS::GameObject::Ptr& pParent, SR_UTILS_NS::StringAtom name, const SR_MATH_NS::FVector3& position) {
        SR_UTILS_NS::GameObject::Ptr pChild(SRNew<SR_UTILS_NS::GameObject>(name));

        if (!pParent->AddChild(pChild.StaticCast<SR_UTILS_NS::SceneObject>())) {
            SR_ERROR("ParticlePresets::AddChildObject() : failed to add child \"{}\"!", name);
            return SR_UTILS_NS::GameObject::Ptr();
        }

        pChild->GetTransform()->SetTranslation(position);

        return pChild;
    }

    void ParticlePresets::SetupFlame(ParticleEffect& effect) {
        effect.main.duration = 1.f;
        effect.main.startLifetime = ParticleMinMaxCurve(0.6f, 1.f);
        effect.main.startSpeed = ParticleMinMaxCurve(0.8f, 1.6f);
        effect.main.startSize = ParticleMinMaxCurve(0.5f, 0.9f);
        effect.main.startRotation = ParticleMinMaxCurve(0.f, 360.f);
        effect.main.simulationSpace = ParticleSimulationSpace::World;
        effect.main.maxParticles = 200;

        effect.emission.rateOverTime = ParticleMinMaxCurve(40.f);

        effect.shape.shapeType = ParticleShapeType::Cone;
        effect.shape.angle = 8.f;
        effect.shape.radius = 0.25f;

        ParticleGradient gradient;
        gradient.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 0.9f, 0.5f, 0.f));
        gradient.keys.emplace_back(0.1f, SR_MATH_NS::FColor(1.f, 0.75f, 0.3f, 1.f));
        gradient.keys.emplace_back(0.5f, SR_MATH_NS::FColor(1.f, 0.35f, 0.08f, 0.7f));
        gradient.keys.emplace_back(1.f, SR_MATH_NS::FColor(0.6f, 0.1f, 0.02f, 0.f));
        effect.colorOverLifetime.enabled = true;
        effect.colorOverLifetime.color = ParticleMinMaxGradient(gradient);

        ParticleCurve size;
        size.keys.emplace_back(0.f, 0.6f);
        size.keys.emplace_back(0.3f, 1.f);
        size.keys.emplace_back(1.f, 0.2f);
        effect.sizeOverLifetime.enabled = true;
        effect.sizeOverLifetime.size = ParticleMinMaxCurve(size, 1.f);

        effect.rotationOverLifetime.enabled = true;
        effect.rotationOverLifetime.angularVelocity = ParticleMinMaxCurve(-45.f, 45.f);
    }

    void ParticlePresets::SetupEmbers(ParticleEffect& effect) {
        effect.main.duration = 1.f;
        effect.main.startLifetime = ParticleMinMaxCurve(0.4f, 1.2f);
        effect.main.startSpeed = ParticleMinMaxCurve(1.5f, 3.5f);
        effect.main.startSize = ParticleMinMaxCurve(0.03f, 0.06f);
        effect.main.startColor = ParticleMinMaxGradient(SR_MATH_NS::FColor(1.f, 0.7f, 0.3f, 1.f));
        effect.main.gravityModifier = 0.3f;
        effect.main.simulationSpace = ParticleSimulationSpace::World;
        effect.main.maxParticles = 100;

        effect.emission.rateOverTime = ParticleMinMaxCurve(12.f);

        effect.shape.shapeType = ParticleShapeType::Cone;
        effect.shape.angle = 25.f;
        effect.shape.radius = 0.2f;

        effect.forceOverLifetime.enabled = true;
        effect.forceOverLifetime.x = ParticleMinMaxCurve(-1.f, 1.f);
        effect.forceOverLifetime.z = ParticleMinMaxCurve(-1.f, 1.f);

        effect.colorOverLifetime.enabled = true;
        effect.colorOverLifetime.color = ParticleMinMaxGradient(ParticleGradient());
        effect.colorOverLifetime.color.gradientMin.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        effect.colorOverLifetime.color.gradientMin.keys.emplace_back(1.f, SR_MATH_NS::FColor(1.f, 0.3f, 0.1f, 0.f));
        effect.colorOverLifetime.color.gradientMax = effect.colorOverLifetime.color.gradientMin;

        effect.renderer.renderMode = ParticleRenderMode::StretchedBillboard;
        effect.renderer.lengthScale = 1.f;
        effect.renderer.velocityScale = 0.06f;
    }

    void ParticlePresets::SetupSmoke(ParticleEffect& effect, float_t scale) {
        effect.main.duration = 1.f;
        effect.main.startLifetime = ParticleMinMaxCurve(2.5f * (0.5f + 0.5f * scale), 4.f * (0.5f + 0.5f * scale));
        effect.main.startSpeed = ParticleMinMaxCurve(0.4f, 0.8f);
        effect.main.startSize = ParticleMinMaxCurve(0.6f * scale, 1.f * scale);
        effect.main.startRotation = ParticleMinMaxCurve(0.f, 360.f);
        effect.main.startColor.mode = ParticleGradientMode::RandomBetweenColors;
        effect.main.startColor.colorMin = SR_MATH_NS::FColor(0.22f, 0.22f, 0.22f, 1.f);
        effect.main.startColor.colorMax = SR_MATH_NS::FColor(0.35f, 0.34f, 0.33f, 1.f);
        effect.main.simulationSpace = ParticleSimulationSpace::World;
        effect.main.maxParticles = 128;

        effect.emission.rateOverTime = ParticleMinMaxCurve(6.f + 4.f * scale);

        effect.shape.shapeType = ParticleShapeType::Cone;
        effect.shape.angle = 15.f;
        effect.shape.radius = 0.3f * scale;

        ParticleGradient gradient;
        gradient.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.f));
        gradient.keys.emplace_back(0.2f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.5f));
        gradient.keys.emplace_back(1.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.f));
        effect.colorOverLifetime.enabled = true;
        effect.colorOverLifetime.color = ParticleMinMaxGradient(gradient);

        effect.sizeOverLifetime.enabled = true;
        effect.sizeOverLifetime.size = ParticleMinMaxCurve(ParticleCurve::Linear(0.6f, 2.f), 1.f);

        effect.rotationOverLifetime.enabled = true;
        effect.rotationOverLifetime.angularVelocity = ParticleMinMaxCurve(-20.f, 20.f);
    }

    void ParticlePresets::SetupSparks(ParticleEffect& effect) {
        effect.main.duration = 1.f;
        effect.main.startLifetime = ParticleMinMaxCurve(0.6f, 1.4f);
        effect.main.startSpeed = ParticleMinMaxCurve(3.f, 6.f);
        effect.main.startSize = ParticleMinMaxCurve(0.03f, 0.05f);
        effect.main.startColor = ParticleMinMaxGradient(SR_MATH_NS::FColor(1.f, 0.8f, 0.4f, 1.f));
        effect.main.gravityModifier = 1.f;
        effect.main.simulationSpace = ParticleSimulationSpace::World;
        effect.main.maxParticles = 300;

        effect.emission.rateOverTime = ParticleMinMaxCurve(60.f);

        effect.shape.shapeType = ParticleShapeType::Cone;
        effect.shape.angle = 30.f;
        effect.shape.radius = 0.05f;

        ParticleGradient gradient;
        gradient.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        gradient.keys.emplace_back(0.6f, SR_MATH_NS::FColor(1.f, 0.6f, 0.2f, 1.f));
        gradient.keys.emplace_back(1.f, SR_MATH_NS::FColor(1.f, 0.2f, 0.05f, 0.f));
        effect.colorOverLifetime.enabled = true;
        effect.colorOverLifetime.color = ParticleMinMaxGradient(gradient);

        effect.renderer.renderMode = ParticleRenderMode::StretchedBillboard;
        effect.renderer.lengthScale = 1.f;
        effect.renderer.velocityScale = 0.05f;
    }

    void ParticlePresets::SetupFireball(ParticleEffect& effect) {
        effect.main.duration = 3.f;
        effect.main.startLifetime = ParticleMinMaxCurve(0.4f, 0.8f);
        effect.main.startSpeed = ParticleMinMaxCurve(1.f, 4.f);
        effect.main.startSize = ParticleMinMaxCurve(0.8f, 1.6f);
        effect.main.startRotation = ParticleMinMaxCurve(0.f, 360.f);
        effect.main.simulationSpace = ParticleSimulationSpace::World;
        effect.main.maxParticles = 100;

        effect.emission.rateOverTime = ParticleMinMaxCurve(0.f);

        ParticleBurst burst;
        burst.countMin = 30;
        burst.countMax = 40;
        effect.emission.bursts.emplace_back(burst);

        effect.shape.shapeType = ParticleShapeType::Sphere;
        effect.shape.radius = 0.3f;

        effect.limitVelocityOverLifetime.enabled = true;
        effect.limitVelocityOverLifetime.drag = ParticleMinMaxCurve(3.f);

        ParticleGradient gradient;
        gradient.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 0.95f, 0.7f, 1.f));
        gradient.keys.emplace_back(0.3f, SR_MATH_NS::FColor(1.f, 0.55f, 0.15f, 0.9f));
        gradient.keys.emplace_back(1.f, SR_MATH_NS::FColor(0.5f, 0.08f, 0.02f, 0.f));
        effect.colorOverLifetime.enabled = true;
        effect.colorOverLifetime.color = ParticleMinMaxGradient(gradient);

        effect.sizeOverLifetime.enabled = true;
        effect.sizeOverLifetime.size = ParticleMinMaxCurve(ParticleCurve::Linear(0.5f, 1.5f), 1.f);

        effect.rotationOverLifetime.enabled = true;
        effect.rotationOverLifetime.angularVelocity = ParticleMinMaxCurve(-60.f, 60.f);
    }

    void ParticlePresets::SetupDebris(ParticleEffect& effect) {
        effect.main.duration = 3.f;
        effect.main.startLifetime = ParticleMinMaxCurve(0.5f, 1.5f);
        effect.main.startSpeed = ParticleMinMaxCurve(6.f, 14.f);
        effect.main.startSize = ParticleMinMaxCurve(0.04f, 0.08f);
        effect.main.startColor = ParticleMinMaxGradient(SR_MATH_NS::FColor(1.f, 0.75f, 0.35f, 1.f));
        effect.main.gravityModifier = 1.f;
        effect.main.simulationSpace = ParticleSimulationSpace::World;
        effect.main.maxParticles = 100;

        effect.emission.rateOverTime = ParticleMinMaxCurve(0.f);

        ParticleBurst burst;
        burst.countMin = 50;
        burst.countMax = 70;
        effect.emission.bursts.emplace_back(burst);

        effect.shape.shapeType = ParticleShapeType::Sphere;
        effect.shape.radius = 0.2f;

        effect.limitVelocityOverLifetime.enabled = true;
        effect.limitVelocityOverLifetime.drag = ParticleMinMaxCurve(1.f);

        effect.colorOverLifetime.enabled = true;
        effect.colorOverLifetime.color = ParticleMinMaxGradient(ParticleGradient());
        effect.colorOverLifetime.color.gradientMin.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        effect.colorOverLifetime.color.gradientMin.keys.emplace_back(1.f, SR_MATH_NS::FColor(1.f, 0.25f, 0.05f, 0.f));
        effect.colorOverLifetime.color.gradientMax = effect.colorOverLifetime.color.gradientMin;

        effect.renderer.renderMode = ParticleRenderMode::StretchedBillboard;
        effect.renderer.lengthScale = 1.f;
        effect.renderer.velocityScale = 0.04f;
    }

    void ParticlePresets::SetupExplosionSmoke(ParticleEffect& effect) {
        effect.main.duration = 3.f;
        effect.main.startLifetime = ParticleMinMaxCurve(2.f, 3.f);
        effect.main.startSpeed = ParticleMinMaxCurve(0.5f, 1.5f);
        effect.main.startSize = ParticleMinMaxCurve(1.2f, 2.f);
        effect.main.startRotation = ParticleMinMaxCurve(0.f, 360.f);
        effect.main.startColor.mode = ParticleGradientMode::RandomBetweenColors;
        effect.main.startColor.colorMin = SR_MATH_NS::FColor(0.12f, 0.11f, 0.1f, 1.f);
        effect.main.startColor.colorMax = SR_MATH_NS::FColor(0.25f, 0.23f, 0.21f, 1.f);
        effect.main.gravityModifier = -0.05f;
        effect.main.simulationSpace = ParticleSimulationSpace::World;
        effect.main.maxParticles = 40;

        effect.emission.rateOverTime = ParticleMinMaxCurve(0.f);

        ParticleBurst burst;
        burst.time = 0.1f;
        burst.countMin = 12;
        burst.countMax = 16;
        effect.emission.bursts.emplace_back(burst);

        effect.shape.shapeType = ParticleShapeType::Sphere;
        effect.shape.radius = 0.5f;

        effect.limitVelocityOverLifetime.enabled = true;
        effect.limitVelocityOverLifetime.drag = ParticleMinMaxCurve(1.f);

        ParticleGradient gradient;
        gradient.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.f));
        gradient.keys.emplace_back(0.1f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.8f));
        gradient.keys.emplace_back(1.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.f));
        effect.colorOverLifetime.enabled = true;
        effect.colorOverLifetime.color = ParticleMinMaxGradient(gradient);

        effect.sizeOverLifetime.enabled = true;
        effect.sizeOverLifetime.size = ParticleMinMaxCurve(ParticleCurve::Linear(0.8f, 2.5f), 1.f);

        effect.rotationOverLifetime.enabled = true;
        effect.rotationOverLifetime.angularVelocity = ParticleMinMaxCurve(-15.f, 15.f);
    }

    void ParticlePresets::SetupDustMotes(ParticleEffect& effect) {
        effect.main.duration = 5.f;
        effect.main.prewarm = true;
        effect.main.startLifetime = ParticleMinMaxCurve(6.f, 10.f);
        effect.main.startSpeed = ParticleMinMaxCurve(0.02f, 0.08f);
        effect.main.startSize = ParticleMinMaxCurve(0.02f, 0.05f);
        effect.main.startColor = ParticleMinMaxGradient(SR_MATH_NS::FColor(1.f, 0.95f, 0.8f, 0.6f));
        effect.main.maxParticles = 200;

        effect.emission.rateOverTime = ParticleMinMaxCurve(15.f);

        effect.shape.shapeType = ParticleShapeType::Box;
        effect.shape.boxSize = SR_MATH_NS::FVector3(6.f, 3.f, 6.f);
        effect.shape.randomizeDirection = 1.f;

        ParticleGradient gradient;
        gradient.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.f));
        gradient.keys.emplace_back(0.2f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        gradient.keys.emplace_back(0.8f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        gradient.keys.emplace_back(1.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.f));
        effect.colorOverLifetime.enabled = true;
        effect.colorOverLifetime.color = ParticleMinMaxGradient(gradient);
    }

    void ParticlePresets::SetupRain(ParticleEffect& effect) {
        effect.main.duration = 1.f;
        effect.main.prewarm = true;
        effect.main.startLifetime = ParticleMinMaxCurve(1.2f);
        /// Прямоугольная форма излучает вверх по оси Y, капли летят в обратную сторону
        effect.main.startSpeed = ParticleMinMaxCurve(-15.f, -12.f);
        effect.main.startSize = ParticleMinMaxCurve(0.02f);
        effect.main.startColor = ParticleMinMaxGradient(SR_MATH_NS::FColor(0.7f, 0.75f, 0.85f, 0.5f));
        effect.main.simulationSpace = ParticleSimulationSpace::World;
        effect.main.maxParticles = 2000;

        effect.emission.rateOverTime = ParticleMinMaxCurve(600.f);

        effect.shape.shapeType = ParticleShapeType::Rectangle;
        effect.shape.boxSize = SR_MATH_NS::FVector3(20.f, 0.f, 20.f);
        effect.shape.position = SR_MATH_NS::FVector3(0.f, 10.f, 0.f);

        effect.renderer.renderMode = ParticleRenderMode::StretchedBillboard;
        effect.renderer.lengthScale = 1.f;
        effect.renderer.velocityScale = 0.04f;
    }

    void ParticlePresets::SetupSnow(ParticleEffect& effect) {
        effect.main.duration = 1.f;
        effect.main.prewarm = true;
        effect.main.startLifetime = ParticleMinMaxCurve(8.f);
        effect.main.startSpeed = ParticleMinMaxCurve(-1.5f, -0.8f);
        effect.main.startSize = ParticleMinMaxCurve(0.04f, 0.09f);
        effect.main.startColor = ParticleMinMaxGradient(SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.9f));
        effect.main.simulationSpace = ParticleSimulationSpace::World;
        effect.main.maxParticles = 2000;

        effect.emission.rateOverTime = ParticleMinMaxCurve(150.f);

        effect.shape.shapeType = ParticleShapeType::Rectangle;
        effect.shape.boxSize = SR_MATH_NS::FVector3(20.f, 0.f, 20.f);
        effect.shape.position = SR_MATH_NS::FVector3(0.f, 8.f, 0.f);

        effect.forceOverLifetime.enabled = true;
        effect.forceOverLifetime.x = ParticleMinMaxCurve(-0.3f, 0.3f);
        effect.forceOverLifetime.z = ParticleMinMaxCurve(-0.3f, 0.3f);

        ParticleGradient gradient;
        gradient.keys.emplace_back(0.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.f));
        gradient.keys.emplace_back(0.1f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        gradient.keys.emplace_back(0.9f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        gradient.keys.emplace_back(1.f, SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.f));
        effect.colorOverLifetime.enabled = true;
        effect.colorOverLifetime.color = ParticleMinMaxGradient(gradient);
    }
}
