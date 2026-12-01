//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_FORCE_FIELD_H
#define SR_ENGINE_GRAPHICS_PARTICLE_FORCE_FIELD_H

#include <Graphics/stdInclude.h>

#include <Utils/ECS/Component.h>
#include <Utils/Math/Vector3.h>

namespace SR_GRAPH_NS {
    class RenderScene;
    struct ParticleForceFieldData;

    SR_ENUM_NS_CLASS_T(ParticleForceFieldShape, uint8_t,
        Sphere, Box
    )

    /// Область, внутри которой на частицы эмиттеров с модулем External Forces действуют силы.
    /// Размеры заданы в осях объекта, масштаб объекта учитывается.
    /// @displayName(Particle Force Field) @category(Render.Particles)
    class SR_GRAPHICS_DLL_API ParticleForceField : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;
        using RenderScenePtr = SR_HTYPES_NS::SharedPtr<RenderScene>;
    public:
        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }
        SR_NODISCARD bool IsUpdatable() const noexcept override { return false; }

        void OnEnable() override;
        void OnDisable() override;
        void OnDestroy() override;

        /// Поле в мировых координатах на текущий кадр
        void FillData(ParticleForceFieldData& data) const;

    private:
        void RegisterField();
        void UnregisterField();

        SR_NODISCARD RenderScenePtr TryGetRenderScene() const;

    private:
        /// @property
        ParticleForceFieldShape m_shape = ParticleForceFieldShape::Sphere;
        /// @property @drag(0.01f) @range(0.f, 100000.f) @condition(This.m_shape == ParticleForceFieldShape::Sphere)
        float_t m_radius = 5.f;
        /// @property @drag(0.01f) @condition(This.m_shape == ParticleForceFieldShape::Box)
        SR_MATH_NS::FVector3 m_boxSize = SR_MATH_NS::FVector3(5.f, 5.f, 5.f);
        /// @property @drag(0.01f) @tooltip(Постоянное ускорение в осях объекта, м/с²)
        SR_MATH_NS::FVector3 m_directional = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        /// @property @drag(0.01f) @tooltip(Ускорение к центру поля, м/с²; отрицательное - от центра)
        float_t m_gravity = 0.f;
        /// @property @drag(0.1f) @tooltip(Угловая скорость вихря вокруг оси Y поля, градусы в секунду; знак задаёт направление)
        float_t m_rotationSpeed = 0.f;
        /// @property @drag(0.01f) @range(0.f, 100.f) @tooltip(Как быстро частица подстраивается под вращение вихря, 1/с; 0 - вихря нет)
        float_t m_rotationAttraction = 2.f;
        /// @property @drag(0.01f) @range(0.f, 100.f) @tooltip(Сопротивление внутри поля: доля скорости, гасимая за секунду)
        float_t m_drag = 0.f;

        bool m_isRegistered = false;
        mutable RenderScenePtr m_renderScene;

    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_FORCE_FIELD_H
