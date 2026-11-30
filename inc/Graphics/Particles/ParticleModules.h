//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_MODULES_H
#define SR_ENGINE_GRAPHICS_PARTICLE_MODULES_H

#include <Graphics/Particles/ParticleValues.h>

#include <Utils/Math/Vector3.h>

namespace SR_GRAPH_NS {
    SR_ENUM_NS_CLASS_T(ParticleSimulationSpace, uint8_t,
        Local, World
    )

    SR_ENUM_NS_CLASS_T(ParticleShapeType, uint8_t,
        Point, Sphere, Hemisphere, Cone, Box, Circle, Edge, Rectangle
    )

    SR_ENUM_NS_CLASS_T(ParticleRenderMode, uint8_t,
        Billboard, StretchedBillboard, HorizontalBillboard, VerticalBillboard, Mesh
    )

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleMainModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleMainModule();

        /// @property @drag(0.01f) @range(0.05f, 1000.f) @tooltip(Длина цикла эмиттера в секундах)
        float_t duration = 5.f;
        /// @property
        bool looping = true;
        /// @property @tooltip(При старте эффект уже находится в состоянии после одного цикла. Только для повторяющихся)
        bool prewarm = false;
        /// @property @tooltip(Задержка перед началом излучения, с)
        ParticleMinMaxCurve startDelay;
        /// @property @tooltip(Время жизни частицы, с)
        ParticleMinMaxCurve startLifetime;
        /// @property @tooltip(Начальная скорость вдоль направления формы)
        ParticleMinMaxCurve startSpeed;
        /// @property
        ParticleMinMaxCurve startSize;
        /// @property @tooltip(Начальный поворот, градусы)
        ParticleMinMaxCurve startRotation;
        /// @property
        ParticleMinMaxGradient startColor;
        /// @property @drag(0.01f) @tooltip(Множитель ускорения свободного падения)
        float_t gravityModifier = 0.f;
        /// @property @tooltip(В World частицы не следуют за перемещением эмиттера)
        ParticleSimulationSpace simulationSpace = ParticleSimulationSpace::Local;
        /// @property @drag(0.01f) @range(0.f, 100.f)
        float_t simulationSpeed = 1.f;
        /// @property @range(1, 1000000)
        uint32_t maxParticles = 1000;
        /// @property @tooltip(0 - новый seed при каждом запуске)
        uint32_t randomSeed = 0;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleBurst : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property @drag(0.01f) @range(0.f, 1000.f) @tooltip(Время от начала цикла, с)
        float_t time = 0.f;
        /// @property
        uint32_t countMin = 30;
        /// @property
        uint32_t countMax = 30;
        /// @property @tooltip(Число повторов, 0 - до конца цикла)
        uint32_t cycles = 1;
        /// @property @drag(0.01f) @range(0.01f, 1000.f)
        float_t interval = 0.1f;
        /// @property @drag(0.01f) @range(0.f, 1.f)
        float_t probability = 1.f;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleEmissionModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleEmissionModule();

        /// @property
        bool enabled = true;
        /// @property @tooltip(Частиц в секунду; время кривой - доля цикла эмиттера)
        ParticleMinMaxCurve rateOverTime;
        /// @property @tooltip(Частиц на единицу пройденного эмиттером пути)
        ParticleMinMaxCurve rateOverDistance;
        /// @property
        SR_UTILS_NS::Vector<ParticleBurst> bursts;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleShapeModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        SR_NODISCARD bool HasRadius() const noexcept;
        SR_NODISCARD bool HasArc() const noexcept;

        /// @property
        bool enabled = true;
        /// @property
        ParticleShapeType shapeType = ParticleShapeType::Cone;
        /// @property @drag(0.01f) @range(0.f, 100000.f) @condition(This.HasRadius())
        float_t radius = 1.f;
        /// @property @drag(0.01f) @range(0.f, 1.f) @condition(This.HasRadius()) @tooltip(0 - излучение с поверхности, 1 - из всего объёма)
        float_t radiusThickness = 1.f;
        /// @property @drag(0.1f) @range(0.f, 90.f) @condition(This.shapeType == ParticleShapeType::Cone)
        float_t angle = 25.f;
        /// @property @drag(0.1f) @range(0.f, 360.f) @condition(This.HasArc())
        float_t arc = 360.f;
        /// @property @condition(This.shapeType == ParticleShapeType::Box || This.shapeType == ParticleShapeType::Rectangle)
        SR_MATH_NS::FVector3 boxSize = SR_MATH_NS::FVector3(1.f, 1.f, 1.f);
        /// @property
        SR_MATH_NS::FVector3 position = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        /// @property @tooltip(Поворот формы, градусы)
        SR_MATH_NS::FVector3 rotation = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        /// @property @drag(0.01f) @range(0.f, 1.f)
        float_t randomizeDirection = 0.f;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Смешивание направления с направлением от центра формы)
        float_t sphericalizeDirection = 0.f;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleVelocityOverLifetimeModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        bool enabled = false;
        /// @property
        ParticleSimulationSpace space = ParticleSimulationSpace::Local;
        /// @property
        ParticleMinMaxCurve x;
        /// @property
        ParticleMinMaxCurve y;
        /// @property
        ParticleMinMaxCurve z;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleLimitVelocityModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleLimitVelocityModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Предельная скорость)
        ParticleMinMaxCurve speed;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Доля превышения скорости, гасимая за секунду)
        float_t dampen = 0.5f;
        /// @property @tooltip(Линейное сопротивление среды)
        ParticleMinMaxCurve drag;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleForceOverLifetimeModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        bool enabled = false;
        /// @property
        ParticleSimulationSpace space = ParticleSimulationSpace::Local;
        /// @property
        ParticleMinMaxCurve x;
        /// @property
        ParticleMinMaxCurve y;
        /// @property
        ParticleMinMaxCurve z;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleColorOverLifetimeModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleColorOverLifetimeModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Умножается на начальный цвет)
        ParticleMinMaxGradient color;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleSizeOverLifetimeModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleSizeOverLifetimeModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Умножается на начальный размер)
        ParticleMinMaxCurve size;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleRotationOverLifetimeModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleRotationOverLifetimeModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Угловая скорость, градусы в секунду)
        ParticleMinMaxCurve angularVelocity;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleTextureSheetModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleTextureSheetModule();

        /// @property
        bool enabled = false;
        /// @property @range(1, 64)
        uint32_t tilesX = 1;
        /// @property @range(1, 64)
        uint32_t tilesY = 1;
        /// @property @tooltip(Номер кадра как доля от числа кадров, 0..1)
        ParticleMinMaxCurve frameOverTime;
        /// @property @tooltip(Начальный кадр как доля от числа кадров, 0..1)
        ParticleMinMaxCurve startFrame;
        /// @property @drag(0.1f) @range(0.f, 1000.f) @tooltip(Сколько раз анимация проигрывается за жизнь частицы)
        float_t cycles = 1.f;
        /// @property @tooltip(Плавный переход между соседними кадрами)
        bool frameBlending = true;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleRendererModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        ParticleRenderMode renderMode = ParticleRenderMode::Billboard;
        /// @property @drag(0.01f) @condition(This.renderMode == ParticleRenderMode::StretchedBillboard) @tooltip(Вытягивание вдоль скорости независимо от её величины)
        float_t lengthScale = 2.f;
        /// @property @drag(0.01f) @condition(This.renderMode == ParticleRenderMode::StretchedBillboard) @tooltip(Вытягивание пропорционально скорости)
        float_t velocityScale = 0.f;
    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_MODULES_H
