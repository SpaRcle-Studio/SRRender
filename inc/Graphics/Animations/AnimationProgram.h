//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_PROGRAM_H
#define SR_ENGINE_GRAPHICS_ANIMATION_PROGRAM_H

#include <Graphics/Animations/AnimationPoseNode.h>

#include <Utils/Types/FlatHashMap.h>

namespace SR_FLUX_NS {
    class FluxGraph;
}

namespace SR_ANIMATIONS_NS {
    struct AnimationProgramInput {
        /// SR_ID_INVALID - не подключен
        uint32_t node = SR_ID_INVALID;
        bool hasValue = false;
        float_t floatValue = 0.f;
        int32_t intValue = 0;
        bool boolValue = false;
    };

    struct AnimationProgramNode {
        const AnimationPoseNode* pNode = nullptr;
        uint32_t graphNodeId = SR_ID_INVALID;
        SR_UTILS_NS::Vector<AnimationProgramInput> inputs;
        /// число входов, к которым подключен выход узла: при нескольких поза узла вычисляется один раз за кадр
        uint32_t consumers = 0;
    };

    /// Граф позы домена Animation, подготовленный для исполнения: узлы, достижимые из Output, в порядке,
    /// где входы идут раньше потребителей. Указатели на узлы действительны, пока граф не изменён
    class SR_GRAPHICS_DLL_API AnimationProgram final : public SR_UTILS_NS::NonCopyable {
    public:
        /// Ошибки пишутся в лог; при ошибке программа пустая
        bool Compile(const SR_FLUX_NS::FluxGraph& graph);
        void Clear();

        SR_NODISCARD bool IsValid() const noexcept { return m_output != SR_ID_INVALID; }
        SR_NODISCARD uint32_t GetOutput() const noexcept { return m_output; }
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationProgramNode>& GetNodes() const noexcept { return m_nodes; }

    private:
        SR_NODISCARD uint32_t CompileNode(const SR_FLUX_NS::FluxGraph& graph, uint32_t nodeId);
        SR_NODISCARD bool CompileValue(const SR_FLUX_NS::FluxGraph& graph, uint32_t sourceNodeId, AnimationProgramInput& input) const;

    private:
        SR_UTILS_NS::Vector<AnimationProgramNode> m_nodes;
        /// идентификатор узла графа -> индекс в m_nodes; SR_ID_INVALID - узел ещё компилируется
        SR_HTYPES_NS::FlatHashMap<uint32_t, uint32_t> m_indices;
        uint32_t m_output = SR_ID_INVALID;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_PROGRAM_H
