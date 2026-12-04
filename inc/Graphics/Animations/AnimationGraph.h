//
// Created by Monika on 23.04.2023.
//

#ifndef SR_ENGINE_ANIMATIONGRAPH_H
#define SR_ENGINE_ANIMATIONGRAPH_H

#include <Graphics/Animations/AnimationProgram.h>
#include <Graphics/Animations/AnimationParameters.h>

#include <Utils/Flux/Graph/FluxGraph.h>
#include <Utils/Resources/DataAsset.h>

namespace SR_ANIMATIONS_NS {
    /// Определение графа: параметры и граф позы (Flux-граф домена Animation). Общее для всех Animator,
    /// которые его используют: состояние проигрывания хранится в AnimationGraphInstance
    /// @noCopyable @noMovable @dontScript
    class SR_GRAPHICS_DLL_API AnimationGraph : public SR_UTILS_NS::AssetData, public SR_UTILS_NS::NonCopyable {
        SR_CLASS()
        using Super = SR_UTILS_NS::AssetData;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationGraph>;

    public:
        AnimationGraph();
        ~AnimationGraph() override;

    public:
        void OnPostLoad() override;
        void CloneTo(SR_UTILS_NS::SRClass& clone) const override;
        /// Граф позы Output <- Clip Player с этим клипом
        void SetSimpleClip(const SR_UTILS_NS::AssetSlot& clip);

        SR_NODISCARD SR_FLUX_NS::FluxGraph* GetPoseGraph() const noexcept { return const_cast<SR_FLUX_NS::FluxGraph*>(m_graph.Get()); }
        /// Собирается при первом обращении после изменения графа позы; nullptr, если граф с ошибками
        SR_NODISCARD const AnimationProgram* GetProgram() const;

        /// Растёт при изменении графа позы и машин в его узлах, экземпляры по ней пересоздают рантайм
        SR_NODISCARD uint64_t GetRevision() const noexcept;
        void IncrementRevision() noexcept { ++m_revision; }

        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationParameter>& GetParameters() const noexcept { return m_parameters; }
        /// Растёт при изменении списка параметров: экземпляры пересобирают значения, не перезапуская стейты
        SR_NODISCARD uint64_t GetParametersRevision() const noexcept { return m_parametersRevision; }
        void AddParameter(const AnimationParameter& parameter);

        /// Logic-граф, который Animator исполняет каждый кадр перед обновлением позы (события Start, Update); nullptr - графа нет
        SR_NODISCARD SR_FLUX_NS::FluxGraph* GetEventGraph() const noexcept { return const_cast<SR_FLUX_NS::FluxGraph*>(m_eventGraph.Get()); }
        void CreateEventGraph();
        void RemoveEventGraph() { m_eventGraph.Reset(); }

        /// Создаёт узел в графе позы, возвращает его идентификатор
        uint32_t AddNode(const SR_FLUX_NS::FluxNativeNode::Ptr& pNode, const SR_MATH_NS::FVector2& position = SR_MATH_NS::FVector2());
        void Link(uint32_t sourceNode, uint32_t targetNode, uint32_t targetPin);
        SR_NODISCARD uint32_t FindOutputNode() const;

    private:
        void MarkParametersDirty() noexcept { ++m_parametersRevision; }
        void EnsurePoseGraph();

    private:
        mutable uint64_t m_revision = 0;
        mutable uint64_t m_poseGraphRevision = SR_UINT64_MAX;
        uint64_t m_parametersRevision = 0;

        mutable AnimationProgram m_program;
        mutable uint64_t m_programRevision = SR_UINT64_MAX;

    private:
        /// @property @onChanged(MarkParametersDirty)
        SR_UTILS_NS::Vector<AnimationParameter> m_parameters;
        /// @property @hidden @notNull @dontInitNull
        SR_FLUX_NS::FluxGraph::Ptr m_graph;
        /// @property @hidden
        SR_FLUX_NS::FluxGraph::Ptr m_eventGraph;

    };

    /// @dontScript @extension(animator)
    class SR_GRAPHICS_DLL_API AnimationGraphAsset final : public SR_UTILS_NS::DataAsset {
        SR_CLASS()
        using Super = SR_UTILS_NS::DataAsset;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationGraphAsset>;

    public:
        void OnAssetLoaded() override;

        SR_NODISCARD AnimationGraph* GetGraph() const;

    };
}

#endif //SR_ENGINE_ANIMATIONGRAPH_H
