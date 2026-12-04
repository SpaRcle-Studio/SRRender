//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_VALUE_NODES_H
#define SR_ENGINE_GRAPHICS_ANIMATION_VALUE_NODES_H

#include <Graphics/Animations/AnimationPoseNode.h>
#include <Graphics/Animations/AnimationParameters.h>

namespace SR_ANIMATIONS_NS {
    struct AnimationValueOp;

    /// Вычисление value-узла в экземпляре графа
    struct SR_GRAPHICS_DLL_API AnimationValueContext {
        AnimationValueContext(UpdateContext& update, const AnimationValueOp& op, const float_t* pValues, AnimationNodeRuntime* pRuntime)
            : update(update)
            , op(op)
            , pValues(pValues)
            , pRuntime(pRuntime)
        { }

        /// Значение подключенного входа, fallback - если пин не подключен
        SR_NODISCARD float_t GetInput(uint32_t pin, float_t fallback) const;

        template<typename T> SR_NODISCARD T& GetRuntime() const { return *static_cast<T*>(pRuntime); }

        UpdateContext& update;
        const AnimationValueOp& op;
        const float_t* pValues = nullptr;
        AnimationNodeRuntime* pRuntime = nullptr;
    };

    /// Узел, вычисляющий значение с одним выходом. Вычисляется каждый кадр до фазы обновления узлов позы.
    /// @abstract
    class SR_GRAPHICS_DLL_API AnimationValueNode : public SR_FLUX_NS::FluxNativeNode {
        SR_CLASS()
        using Super = SR_FLUX_NS::FluxNativeNode;
    public:
        SR_NODISCARD bool SupportsDomain(SR_FLUX_NS::FluxGraphDomain domain) const override;

        SR_NODISCARD virtual AnimationNodeRuntime::Ptr CreateRuntime() const;
        SR_NODISCARD virtual float_t Compute(const AnimationValueContext& context) const { return 0.f; }

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationGetParameterRuntime final : public AnimationNodeRuntime {
    public:
        uint32_t id = AnimationParameterValues::InvalidId;
        uint64_t generation = SR_UINT64_MAX;

    };

    /// Значение параметра графа. Тип выхода задаётся настройкой и должен совпадать с типом параметра
    /// @category(Values)
    class SR_GRAPHICS_DLL_API AnimationGetParameterNode final : public AnimationValueNode {
        SR_CLASS()
        using Super = AnimationValueNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override;
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        SR_NODISCARD float_t Compute(const AnimationValueContext& context) const override;

        /// Меняет и тип выхода, граф пересобирается
        void SetParameter(SR_UTILS_NS::StringAtom name, AnimationParameterType type);
        SR_NODISCARD SR_UTILS_NS::StringAtom GetParameter() const noexcept { return m_parameter; }

    private:
        /// @property
        SR_UTILS_NS::StringAtom m_parameter;
        /// @property
        AnimationParameterType m_type = AnimationParameterType::Float;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationInterpToRuntime final : public AnimationNodeRuntime {
    public:
        void Reset() override { isInitialized = false; }

    public:
        float_t current = 0.f;
        bool isInitialized = false;

    };

    /// Плавно ведёт значение к Target со скоростью Speed (доля оставшегося пути в секунду).
    /// Первый кадр после пересоздания экземпляра сразу отдаёт Target
    /// @category(Values)
    class SR_GRAPHICS_DLL_API AnimationInterpToNode final : public AnimationValueNode {
        SR_CLASS()
        using Super = AnimationValueNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Interp To"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        SR_NODISCARD float_t Compute(const AnimationValueContext& context) const override;

        void SetSpeed(float_t speed) noexcept { m_speed = speed; }

    private:
        /// @property @drag(0.1f) @tooltip(Используется, если пин Speed не подключен; 0 - без сглаживания)
        float_t m_speed = 5.f;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_VALUE_NODES_H
