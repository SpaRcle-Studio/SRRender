//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_PROGRAM_H
#define SR_ENGINE_GRAPHICS_ANIMATION_PROGRAM_H

#include <Graphics/Animations/AnimationPoseNode.h>

#include <Utils/Reflection/ReflectedType.h>
#include <Utils/Types/FlatHashMap.h>

namespace SR_FLUX_NS {
    class FluxGraph;
    class FluxGraphNode;
}

namespace SR_UTILS_NS::Reflection {
    class Method;
}

namespace SR_ANIMATIONS_NS {
    class AnimationValueNode;

    /// Pose - выход графа Output Pose, Rule - Transition Result (правило перехода)
    enum class AnimationProgramKind : uint8_t {
        Pose,
        Rule
    };

    struct AnimationProgramInput {
        /// индекс узла программы для пина позы, SR_ID_INVALID - не подключен
        uint32_t node = SR_ID_INVALID;
        /// ячейка значений для пина значения, SR_ID_INVALID - не подключен
        uint32_t value = SR_ID_INVALID;
    };

    struct AnimationProgramNode {
        const AnimationPoseNode* pNode = nullptr;
        uint32_t graphNodeId = SR_ID_INVALID;
        SR_UTILS_NS::Vector<AnimationProgramInput> inputs;
        /// число входов, к которым подключен выход узла: при нескольких поза узла вычисляется один раз за кадр
        uint32_t consumers = 0;
    };

    /// Вычисление одной ячейки значений: метод синглтона с числовыми аргументами или value-узел
    struct AnimationValueOp {
        static constexpr uint32_t MaxInputs = 8;

        AnimationValueOp() {
            inputs.fill(SR_UINT32_MAX);
            argumentKinds.fill(SR_UTILS_NS::Reflection::TypeKind::Unknown);
        }

        const AnimationValueNode* pNode = nullptr;
        const SR_UTILS_NS::Reflection::Method* pMethod = nullptr;
        /// мета синглтона-владельца метода; объект синглтона получает рантайм программы
        const SR_UTILS_NS::SRClassMeta* pOwnerMeta = nullptr;
        std::array<SR_UTILS_NS::Reflection::TypeKind, MaxInputs> argumentKinds;
        SR_UTILS_NS::Reflection::TypeKind resultKind = SR_UTILS_NS::Reflection::TypeKind::Unknown;
        uint32_t argumentCount = 0;
        /// ячейки входов по пинам узла, SR_ID_INVALID - пин не подключен
        std::array<uint32_t, MaxInputs> inputs;
        uint32_t output = SR_ID_INVALID;
    };

    /// Перевод скаляров (SR_FLUX_NS::IsFluxScalarType) в ячейки float и обратно
    class SR_GRAPHICS_DLL_API AnimationScalar final {
    public:
        AnimationScalar() = delete;

    public:
        /// pData - место под значение типа kind, не меньше 8 байт с выравниванием 8
        static void Write(SR_UTILS_NS::Reflection::TypeKind kind, float_t value, void* pData);
        SR_NODISCARD static float_t Read(SR_UTILS_NS::Reflection::TypeKind kind, const void* pData);

    private:
        /// Округляет и ограничивает диапазоном T: приведение float вне диапазона целого - UB
        template<typename T> SR_NODISCARD static T ToInteger(float_t value);

    };

    /// Граф позы домена Animation, подготовленный для исполнения: узлы позы, достижимые из Output, в порядке,
    /// где входы идут раньше потребителей, и операции над ячейками значений в порядке зависимостей.
    /// Указатели на узлы действительны, пока граф не изменён
    class SR_GRAPHICS_DLL_API AnimationProgram final : public SR_UTILS_NS::NonCopyable {
    public:
        /// Ошибки пишутся в лог; при ошибке программа пустая
        bool Compile(const SR_FLUX_NS::FluxGraph& graph, AnimationProgramKind kind = AnimationProgramKind::Pose);
        void Clear();

        SR_NODISCARD bool IsValid() const noexcept { return m_output != SR_ID_INVALID; }
        SR_NODISCARD uint32_t GetOutput() const noexcept { return m_output; }
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationProgramNode>& GetNodes() const noexcept { return m_nodes; }
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationValueOp>& GetValueOps() const noexcept { return m_valueOps; }
        /// Начальные значения ячеек: константы, у остальных ячеек 0
        SR_NODISCARD const SR_UTILS_NS::Vector<float_t>& GetInitialValues() const noexcept { return m_initialValues; }

    private:
        SR_NODISCARD uint32_t CompileNode(const SR_FLUX_NS::FluxGraph& graph, uint32_t nodeId);
        /// ячейка значения выходного пина узла, SR_ID_INVALID - ошибка
        SR_NODISCARD uint32_t CompileValue(const SR_FLUX_NS::FluxGraph& graph, uint32_t nodeId, uint32_t pin);
        SR_NODISCARD uint32_t CompileMethod(const SR_FLUX_NS::FluxGraph& graph, const SR_FLUX_NS::FluxGraphNode& node);
        SR_NODISCARD uint32_t CompileValueNode(const SR_FLUX_NS::FluxGraph& graph, const SR_FLUX_NS::FluxGraphNode& node, const AnimationValueNode& valueNode);
        SR_NODISCARD uint32_t AddConstant(float_t value);
        SR_NODISCARD static bool ReadConstant(const SR_UTILS_NS::Reflection::Value& value, float_t& result);

    private:
        SR_UTILS_NS::Vector<AnimationProgramNode> m_nodes;
        SR_UTILS_NS::Vector<AnimationValueOp> m_valueOps;
        SR_UTILS_NS::Vector<float_t> m_initialValues;

        /// идентификатор узла графа -> индекс в m_nodes; SR_ID_INVALID - узел ещё компилируется
        SR_HTYPES_NS::FlatHashMap<uint32_t, uint32_t> m_indices;
        /// выходной пин узла графа -> ячейка значений; SR_ID_INVALID - значение ещё компилируется
        SR_HTYPES_NS::FlatHashMap<uint64_t, uint32_t> m_valueSlots;
        uint32_t m_output = SR_ID_INVALID;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_PROGRAM_H
