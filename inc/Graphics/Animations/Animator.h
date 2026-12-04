//
// Created by Monika on 07.01.2023.
//

#ifndef SR_ENGINE_ANIMATOR_H
#define SR_ENGINE_ANIMATOR_H

#include <Graphics/Animations/AnimationKey.h>
#include <Graphics/Animations/Skeleton.h>
#include <Graphics/Animations/AnimationGraph.h>
#include <Graphics/Animations/AnimationGraphInstance.h>
#include <Graphics/Animations/AnimationClip.h>
#include <Graphics/Animations/AnimationStateMachine.h>
#include <Graphics/IK/IKSystem.h>

#include <Utils/Animations/PosePostProcessor.h>
#include <Utils/ECS/EntityRef.h>
#include <Utils/ECS/Component.h>

namespace SR_ANIMATIONS_NS {
    class AnimationClip;
    class AnimationChannel;

    /// @category(Animations)
    class SR_GRAPHICS_DLL_API Animator : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;
    public:
        Animator();
        ~Animator() override;

    public:
        void FixedUpdate() override;
        void Update(float_t dt) override;

        void OnAttached() override;
        void OnDestroy() override;

        void Start() override;

        /// @method
        void SetGraph(const SR_UTILS_NS::Path& path);
        /// @method
        void SetClip(const SR_UTILS_NS::Path& path);

        /// @method
        void SetBool(SR_UTILS_NS::StringAtom name, bool value);
        /// @method
        void SetInt(SR_UTILS_NS::StringAtom name, int32_t value);
        /// @method
        void SetFloat(SR_UTILS_NS::StringAtom name, float_t value);
        /// @method
        void SetString(SR_UTILS_NS::StringAtom name, SR_UTILS_NS::StringView value);
        /// @method
        void FastForwardState(SR_UTILS_NS::StringAtom name);

        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::Optional<bool> GetBool(const SR_UTILS_NS::StringAtom& name) const;
        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::Optional<int32_t> GetInt(const SR_UTILS_NS::StringAtom& name) const;
        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::Optional<float_t> GetFloat(const SR_UTILS_NS::StringAtom& name) const;
        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::Optional<SR_UTILS_NS::String> GetString(const SR_UTILS_NS::StringAtom& name) const;

        SR_NODISCARD SR_UTILS_NS::Path GetGraphPath() const noexcept;
        SR_NODISCARD AnimationGraph* GetGraph() const noexcept;
        SR_NODISCARD AnimationGraphInstance* GetGraphInstance() const noexcept { return m_instance.Get(); }
        SR_NODISCARD SR_UTILS_NS::AssetSlot& GetGraphSlot() noexcept { return m_animationGraph; }
        SR_NODISCARD SR_HTYPES_NS::Ref<Skeleton> GetSkeleton() noexcept;
        SR_NODISCARD bool CanInspectGraph() const noexcept;

        /// @method @editorButton @condition(This.CanInspectGraph())
        void InspectGraph();

        /// Применяет изменения источников графа и клипа: смену файла, режима, перезагрузку файла
        void SyncSources();

    private:
        void UpdateInternal(float_t dt);
        void SetGraphInternal(const AnimationGraph::Ptr& pGraph);

    private:
        /// @property
        SR_UTILS_NS::EntityRef<Skeleton> m_skeleton;

        /// @property @group(Advanced) @drag(0.01f)
        float_t m_tolerance = 1.0f;
        /// @property @group(Advanced)
        bool m_sync = false;
        /// @property @group(Advanced)
        SR_UTILS_NS::Vector<SR_UTILS_NS::EntityRef<IKSystem>> m_IKSystems;
        /// @property @group(Advanced) @tooltip(Вызываются после анимации и IK. Например Bone Dynamics)
        SR_UTILS_NS::Vector<SR_UTILS_NS::EntityRef<PosePostProcessor>> m_posePostProcessors;

        /// @property @tooltip(Клип перекрывает граф: Animator проигрывает только его)
        SR_UTILS_NS::AssetSlot m_animationClip;
        /// @property
        SR_UTILS_NS::AssetSlot m_animationGraph;

        SR_UTILS_NS::Vector<bool> m_preparedIKSystems;

        SR_HTYPES_NS::Ref<AnimationGraph> m_graph;
        AnimationGraphInstance::Ptr m_instance;
        uint64_t m_syncedRevision = SR_UINT64_MAX;
        bool m_isSimpleClipGraph = false;
        uint64_t m_frame = 0;

    };
}

#endif //SR_ENGINE_ANIMATOR_H
