//
// Created by Monika on 23.04.2023.
//

#ifndef SR_ENGINE_ANIMATIONGRAPH_H
#define SR_ENGINE_ANIMATIONGRAPH_H

#include <Graphics/Animations/AnimationGraphNode.h>

#include <Utils/Resources/Asset.h>

namespace SR_ANIMATIONS_NS {
    class AnimationClip;
    class AnimationGraphAsset;

    /// Определение графа. Общее для всех Animator, которые его используют: состояние проигрывания
    /// хранится в AnimationGraphInstance
    class SR_GRAPHICS_DLL_API AnimationGraph : public IAnimationDataSet {
        SR_CLASS()
        using Hash = uint64_t;
        using Super = IAnimationDataSet;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationGraph>;

    public:
        AnimationGraph();
        ~AnimationGraph() override;

    public:
        void OnPostLoad() override;
        void CloneTo(SR_UTILS_NS::SRClass& clone) const override;
        void SetSimpleClip(const SR_HTYPES_NS::Ref<AnimationClip>& pClip);

        SR_NODISCARD AnimationGraphNode* GetNode(uint64_t index) const;
        SR_NODISCARD uint64_t GetNodeIndex(const AnimationGraphNode* pNode) const;
        SR_NODISCARD AnimationGraphNode* GetFinal() const;
        SR_NODISCARD uint32_t GetNodesCount() const noexcept { return static_cast<uint32_t>(m_nodes.size()); }
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationGraphNode::Ptr>& GetNodes() const noexcept { return m_nodes; }
        SR_NODISCARD const SR_UTILS_NS::Path& GetPath() const noexcept;
        SR_NODISCARD AnimationGraphAsset* GetAsset() const noexcept { return m_pAsset ? m_pAsset : m_pOwnerAsset; }

        /// Растёт при изменении структуры графа (ноды, стейты, переходы), экземпляры по ней пересоздают рантайм
        SR_NODISCARD uint64_t GetRevision() const noexcept { return m_revision; }
        void IncrementRevision() noexcept { ++m_revision; }

        void ForEachNode(const SR_HTYPES_NS::Function<void(AnimationGraphNode&)>& callback);
        void ForEachNode(const SR_HTYPES_NS::Function<void(const AnimationGraphNode&)>& callback) const;

        template<class T, typename... Args> T* CreateNode(Args&& ...args) {
            return AddNode(new T(std::forward<Args>(args)...));
        }

        template<class T> T* AddNode(T* pNode) {
            SR_STATIC_ASSERT2((std::is_base_of_v<AnimationGraphNode, T>), "T must be derived from AnimationGraphNode");
            m_nodes.emplace_back(pNode);
            pNode->SetGraph(this);
            IncrementRevision();
            return pNode;
        }

        bool RemoveNode(uint64_t index);
        bool RemoveNode(AnimationGraphNode* pNode);
        bool RemoveNodes(SR_UTILS_NS::StringAtom name);

        /// Удерживает ассет (use point) - для копий графа, редактируемых отдельно от ассета
        void SetAsset(AnimationGraphAsset* pAsset);
        /// Ассет, которому принадлежит граф, без удержания
        void SetOwnerAsset(AnimationGraphAsset* pAsset) noexcept { m_pOwnerAsset = pAsset; }

    private:
        AnimationGraphAsset* m_pAsset = nullptr;
        AnimationGraphAsset* m_pOwnerAsset = nullptr;
        uint64_t m_revision = 0;

    private:
        /// @property
        SR_UTILS_NS::Vector<AnimationGraphNode::Ptr> m_nodes;

    };

    /// @dontScript @extension(animator)
    class SR_GRAPHICS_DLL_API AnimationGraphAsset : public SR_UTILS_NS::Asset {
        SR_CLASS()
        using Super = SR_UTILS_NS::Asset;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationGraphAsset>;

    public:
        AnimationGraphAsset();
        ~AnimationGraphAsset() override;

        void OnAssetLoaded() override;

    public:
        const AnimationGraph& GetData() const noexcept;
        AnimationGraph& GetDataMutable() const noexcept;
        SR_NODISCARD const AnimationGraph::Ptr& GetDataPtr() const noexcept;

    private:
        /// @property @noHeader @notNull @dontInitNull
        mutable AnimationGraph::Ptr m_data;

    };
}

#endif //SR_ENGINE_ANIMATIONGRAPH_H
