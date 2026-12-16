//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_MODULES_H
#define SR_ENGINE_GRAPHICS_PARTICLE_MODULES_H

#include <Graphics/Particles/ParticleValues.h>

#include <Utils/Math/Vector2.h>
#include <Utils/Math/Vector3.h>
#include <Utils/Types/IRawMeshHolder.h>
#include <Utils/Common/RaycastHit.h>

namespace SR_GRAPH_NS {
    SR_ENUM_NS_CLASS_T(ParticleSimulationSpace, uint8_t,
        Local, World
    )

    SR_ENUM_NS_CLASS_T(ParticleShapeType, uint8_t,
        Point, Sphere, Hemisphere, Cone, Box, Circle, Edge, Rectangle, Mesh
    )

    SR_ENUM_NS_CLASS_T(ParticleMeshShapeMode, uint8_t,
        Vertex, Edge, Triangle
    )

    /// Что делать с объектом, когда эмиттер закончил излучение и все его частицы погибли
    SR_ENUM_NS_CLASS_T(ParticleStopAction, uint8_t,
        None, Disable, Destroy
    )

    /// PauseUntilReplaced - частица в конце жизни замирает и исчезает только когда её место займёт новая,
    /// LoopUntilReplaced - время жизни идёт по кругу до замены
    SR_ENUM_NS_CLASS_T(ParticleRingBufferMode, uint8_t,
        Disabled, PauseUntilReplaced, LoopUntilReplaced
    )

    /// World - столкновения с коллайдерами физики сцены
    SR_ENUM_NS_CLASS_T(ParticleCollisionType, uint8_t,
        Planes, World
    )

    /// Initial - скорость эмиттера добавляется при рождении, Current - всё время жизни, вслед за эмиттером
    SR_ENUM_NS_CLASS_T(ParticleInheritVelocityMode, uint8_t,
        Initial, Current
    )

    SR_ENUM_NS_CLASS_T(ParticleRenderMode, uint8_t,
        Billboard, StretchedBillboard, HorizontalBillboard, VerticalBillboard, Mesh, Ribbon
    )

    SR_ENUM_NS_CLASS_T(ParticleSortMode, uint8_t,
        None, ByDistance, OldestInFront, YoungestInFront
    )

    SR_ENUM_NS_CLASS_T(ParticleCullingMode, uint8_t,
        Automatic, AlwaysSimulate, Pause, PauseAndCatchup
    )

    /// Trail - точки вдоль пути частицы через равные расстояния (шаг задаёт дочерний эмиттер).
    /// Manual - по вызову ParticleSystem::TriggerSubEmitter у родительского эмиттера.
    SR_ENUM_NS_CLASS_T(ParticleSubEmitterEvent, uint8_t,
        None, Birth, Death, Collision, Trail, Manual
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
        /// @property @tooltip(Размеры по осям задаются отдельно: X - startSize, Y и Z - свои кривые. Z действует только в режиме Mesh)
        bool startSize3D = false;
        /// @property @tooltip(Начальный размер, при startSize3D - по оси X)
        ParticleMinMaxCurve startSize;
        /// @property @condition(This.startSize3D)
        ParticleMinMaxCurve startSizeY;
        /// @property @condition(This.startSize3D)
        ParticleMinMaxCurve startSizeZ;
        /// @property @tooltip(Поворот меша по всем осям: X и Z - свои кривые, startRotation - вокруг Y. Только режим Mesh)
        bool startRotation3D = false;
        /// @property @tooltip(Начальный поворот, градусы: у билборда - в плоскости экрана, у меша - вокруг оси Y)
        ParticleMinMaxCurve startRotation;
        /// @property @condition(This.startRotation3D)
        ParticleMinMaxCurve startRotationX;
        /// @property @condition(This.startRotation3D)
        ParticleMinMaxCurve startRotationZ;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Доля частиц с поворотом и вращением в обратную сторону)
        float_t flipRotation = 0.f;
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
        /// @property @tooltip(Поведение вне поля зрения камеры. Automatic: повторяющийся эффект замирает, однократный симулируется)
        ParticleCullingMode cullingMode = ParticleCullingMode::Automatic;
        /// @property @tooltip(Действие с объектом после окончания эффекта: излучение завершено и частиц не осталось)
        ParticleStopAction stopAction = ParticleStopAction::None;
        /// @property @tooltip(Частицы живут, пока их не заменят новые: при заполнении maxParticles новая частица занимает место самой старой)
        ParticleRingBufferMode ringBufferMode = ParticleRingBufferMode::Disabled;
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
        /// @property @condition(This.shapeType == ParticleShapeType::Mesh) @tooltip(Меш, с поверхности которого излучаются частицы, в осях формы)
        SR_HTYPES_NS::RawMeshHolder mesh;
        /// @property @condition(This.shapeType == ParticleShapeType::Mesh) @tooltip(Точки рождения: вершины, рёбра или поверхность треугольников с учётом площади)
        ParticleMeshShapeMode meshMode = ParticleMeshShapeMode::Triangle;
        /// @property @drag(0.01f) @condition(This.shapeType == ParticleShapeType::Mesh) @tooltip(Сдвиг точки рождения вдоль нормали меша, м)
        float_t meshNormalOffset = 0.f;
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
        /// @property @tooltip(Вращение вокруг центра по оси X пространства модуля, градусы в секунду)
        ParticleMinMaxCurve orbitalX;
        /// @property @tooltip(Вращение вокруг центра по оси Y пространства модуля, градусы в секунду)
        ParticleMinMaxCurve orbitalY;
        /// @property @tooltip(Вращение вокруг центра по оси Z пространства модуля, градусы в секунду)
        ParticleMinMaxCurve orbitalZ;
        /// @property @tooltip(Скорость от центра вращения, отрицательная - к центру)
        ParticleMinMaxCurve radial;
        /// @property @tooltip(Центр вращения относительно эмиттера, в его локальных осях)
        SR_MATH_NS::FVector3 orbitalOffset = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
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
        /// @property @tooltip(Свои кривые по осям: X - size, Y и Z - отдельные. Z действует только в режиме Mesh)
        bool separateAxes = false;
        /// @property @tooltip(Умножается на начальный размер)
        ParticleMinMaxCurve size;
        /// @property @condition(This.separateAxes)
        ParticleMinMaxCurve sizeY;
        /// @property @condition(This.separateAxes)
        ParticleMinMaxCurve sizeZ;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleRotationOverLifetimeModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleRotationOverLifetimeModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Вращение меша и по осям X, Z (angularVelocity - вокруг Y). Только режим Mesh)
        bool separateAxes = false;
        /// @property @tooltip(Угловая скорость, градусы в секунду: у билборда - в плоскости экрана, у меша - вокруг оси Y)
        ParticleMinMaxCurve angularVelocity;
        /// @property @condition(This.separateAxes)
        ParticleMinMaxCurve angularVelocityX;
        /// @property @condition(This.separateAxes)
        ParticleMinMaxCurve angularVelocityZ;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleRotationBySpeedModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleRotationBySpeedModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Угловая скорость, градусы в секунду; время кривой - скорость в диапазоне speedRange)
        ParticleMinMaxCurve angularVelocity;
        /// @property @tooltip(Скорость, соответствующая началу и концу кривой)
        SR_MATH_NS::FVector2 speedRange = SR_MATH_NS::FVector2(0.f, 1.f);
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleInheritVelocityModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleInheritVelocityModule();

        /// @property
        bool enabled = false;
        /// @property
        ParticleInheritVelocityMode mode = ParticleInheritVelocityMode::Initial;
        /// @property @tooltip(Доля скорости эмиттера; время кривой - время жизни частицы)
        ParticleMinMaxCurve multiplier;
    };

    /// Силы от компонентов ParticleForceField на сцене и от ветра мира (WorldWind).
    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleExternalForcesModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        bool enabled = false;
        /// @property @drag(0.01f) @tooltip(Множитель всех сил полей)
        float_t multiplier = 1.f;
        /// @property @tooltip(Поля, объекты которых имеют подходящий тег)
        SR_UTILS_NS::LayerMask influenceMask;
        /// @property @drag(0.01f) @range(0.f, 100.f) @tooltip(Как быстро ветер мира увлекает частицу: 1/с. 0 - ветер не действует)
        float_t windInfluence = 0.f;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleColorBySpeedModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleColorBySpeedModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Умножается на цвет; время градиента - скорость в диапазоне speedRange)
        ParticleMinMaxGradient color;
        /// @property @tooltip(Скорость, соответствующая началу и концу градиента)
        SR_MATH_NS::FVector2 speedRange = SR_MATH_NS::FVector2(0.f, 1.f);
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleSizeBySpeedModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleSizeBySpeedModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Умножается на размер; время кривой - скорость в диапазоне speedRange)
        ParticleMinMaxCurve size;
        /// @property @tooltip(Скорость, соответствующая началу и концу кривой)
        SR_MATH_NS::FVector2 speedRange = SR_MATH_NS::FVector2(0.f, 1.f);
    };

    /// Скорость от вихревого (curl) шума: поле бездивергентное, частицы закручиваются, а не сжимаются в точки.
    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleNoiseModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleNoiseModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Своя сила по осям: X - strength, Y и Z - отдельные)
        bool separateAxes = false;
        /// @property @tooltip(Скорость, добавляемая шумом; время кривой - время жизни частицы)
        ParticleMinMaxCurve strength;
        /// @property @condition(This.separateAxes)
        ParticleMinMaxCurve strengthY;
        /// @property @condition(This.separateAxes)
        ParticleMinMaxCurve strengthZ;
        /// @property @drag(0.01f) @range(0.001f, 100.f) @tooltip(Частота шума в пространстве, 1/м)
        float_t frequency = 0.5f;
        /// @property @drag(0.01f) @range(0.f, 100.f) @tooltip(Скорость изменения поля во времени)
        float_t scrollSpeed = 0.f;
        /// @property @range(1, 4)
        uint32_t octaves = 1;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Вклад каждой следующей октавы)
        float_t octaveMultiplier = 0.5f;
        /// @property @drag(0.01f) @range(1.f, 4.f) @tooltip(Рост частоты каждой следующей октавы)
        float_t octaveScale = 2.f;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleCollisionPlane : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        SR_MATH_NS::FVector3 point = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        /// @property
        SR_MATH_NS::FVector3 normal = SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleCollisionModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        bool enabled = false;
        /// @property @tooltip(Planes - заданные плоскости, World - коллайдеры физики сцены)
        ParticleCollisionType type = ParticleCollisionType::Planes;
        /// @property @condition(This.type == ParticleCollisionType::World) @tooltip(Коллайдеры, объекты которых имеют подходящий тег)
        SR_UTILS_NS::LayerMask collidesWith;
        /// @property @range(0, 100000) @condition(This.type == ParticleCollisionType::World)
        /// @tooltip(Запросов к физике за шаг, 0 - без ограничения. Остальные частицы проверяются на следующих шагах по очереди)
        uint32_t maxQueriesPerStep = 512;
        /// @property @tooltip(Пространство, в котором заданы плоскости) @condition(This.type == ParticleCollisionType::Planes)
        ParticleSimulationSpace space = ParticleSimulationSpace::Local;
        /// @property @condition(This.type == ParticleCollisionType::Planes)
        SR_UTILS_NS::Vector<ParticleCollisionPlane> planes;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Доля касательной скорости, теряемая при ударе)
        float_t dampen = 0.f;
        /// @property @drag(0.01f) @range(0.f, 2.f) @tooltip(Доля нормальной скорости, сохраняемая при отскоке)
        float_t bounce = 0.5f;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Доля времени жизни, теряемая при ударе)
        float_t lifetimeLoss = 0.f;
        /// @property @drag(0.01f) @range(0.f, 10000.f) @tooltip(Частица, чья скорость после удара меньше, исчезает)
        float_t minKillSpeed = 0.f;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Радиус столкновения как доля размера частицы)
        float_t radiusScale = 0.5f;
    };

    /// Каждая излучённая частица становится цепочкой частиц-точек от точки формы вдоль её направления до цели:
    /// пересечения с плоскостями Collision (там же событие Collision) или длины. Точки одной цепочки - одна лента в режиме Ribbon.
    /// Время жизни, размер и цвет из Main одни на всю цепочку, движение и модули по времени жизни у точек обычные.
    /// Молнии, трещины, корни, лучи: изломы - jaggedness, ветвление - branch*, дрожание точек - модуль Jitter.
    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleChainModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleChainModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Длина цепочки, если она ни во что не попала)
        ParticleMinMaxCurve length;
        /// @property @range(1, 6) @tooltip(Число делений пополам: отрезков 2^n, точек на одну больше)
        uint32_t subdivisions = 4;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Отклонение середины от прямой как доля длины, на каждом делении вдвое меньше)
        float_t jaggedness = 0.15f;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Сужение к концу: 0 - одинаковый размер точек, 1 - конец нулевого размера)
        float_t taper = 0.5f;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Вероятность каждого ответвления)
        float_t branchProbability = 0.f;
        /// @property @range(0, 8)
        uint32_t maxBranches = 2;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Длина ответвления как доля длины цепочки)
        float_t branchLength = 0.4f;
        /// @property @drag(0.01f) @range(0.f, 100.f) @tooltip(Скорость события удара: при рождении вдоль отражённого направления, затем вдоль нормали плоскости)
        float_t impactSpeed = 3.f;
        /// @property @drag(0.1f) @range(0.f, 1000.f) @tooltip(События удара в секунду, пока конец цепочки касается плоскости, сверх события при рождении)
        float_t impactEventRate = 0.f;
    };

    /// Частица блуждает вокруг своего пути: смещение плавно меняет направление со временем и не влияет на скорость.
    /// Вес смещения у обычных частиц 1, у точек цепочки - 0 на концах и больше к середине; точки с общим ключом
    /// (начало ответвления и точка крепления) смещаются одинаково.
    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleJitterModule : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleJitterModule();

        /// @property
        bool enabled = false;
        /// @property @tooltip(Наибольшее смещение, м; время кривой - время жизни частицы)
        ParticleMinMaxCurve amplitude;
        /// @property @drag(0.1f) @range(0.1f, 100.f) @tooltip(Сколько раз в секунду смещение меняет направление)
        float_t frequency = 12.f;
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

        ParticleRendererModule();

        /// @property
        ParticleRenderMode renderMode = ParticleRenderMode::Billboard;
        /// @property @drag(0.01f) @condition(This.renderMode == ParticleRenderMode::StretchedBillboard) @tooltip(Вытягивание вдоль скорости независимо от её величины)
        float_t lengthScale = 2.f;
        /// @property @drag(0.01f) @condition(This.renderMode == ParticleRenderMode::StretchedBillboard) @tooltip(Вытягивание пропорционально скорости)
        float_t velocityScale = 0.f;
        /// @property @tooltip(Порядок отрисовки внутри эмиттера. ByDistance нужен для смешивания Alpha) @condition(This.renderMode != ParticleRenderMode::Ribbon)
        ParticleSortMode sortMode = ParticleSortMode::None;
        /// @property @range(1, 64) @condition(This.renderMode == ParticleRenderMode::Ribbon)
        /// @tooltip(Число лент: частицы раздаются по ним по очереди рождения. У дочернего эмиттера своя лента от каждой родительской частицы, это число не действует)
        uint32_t ribbonCount = 1;
        /// @property @condition(This.renderMode == ParticleRenderMode::Ribbon)
        /// @tooltip(Множитель ширины вдоль ленты: время кривой 0 - голова, 1 - хвост. Действует вместе с размером частицы)
        ParticleMinMaxCurve ribbonWidthOverTrail;
    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_MODULES_H
