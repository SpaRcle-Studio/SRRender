//
// Created by Igor on 08/12/2022.
//

#ifndef SR_ENGINE_SKELETON_H
#define SR_ENGINE_SKELETON_H

#include <Graphics/Memory/SSBO.h>
#include <Graphics/Animations/Bone.h>
#include <Graphics/Animations/AnimationPose.h>
#include <Graphics/Animations/AnimationBoneMask.h>
#include <Utils/Animations/SkeletonRig.h>

#include <Utils/ECS/Component.h>
#include <Utils/ECS/EntityRef.h>
#include <Utils/Types/IRawMeshHolder.h>
#include <Utils/Types/FlatHashMap.h>
#include <Utils/Common/Subscription.h>
#include <Utils/Resources/ResourceRef.h>

namespace SR_GRAPH_NS {
    class RenderScene;
    class SSBOInstance;
}

namespace SR_ANIMATIONS_NS {
    /// @category(Animations)
    class SR_GRAPHICS_DLL_API Skeleton : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;
    public:
        using Ptr = SR_HTYPES_NS::Ref<Skeleton>;
        using RenderScenePtr = SR_HTYPES_NS::Ref<RenderScene>;

    public:
        ~Skeleton() override;

    public:
        static Skeleton::Ptr ImportSkeletonFromRawMesh(const SR_HTYPES_NS::RawMesh& rawMesh);

        void LateUpdate() override;

        void OnPostLoad() override;

        void OnEnable() override;
        void OnDisable() override;

        void OnAttached() override;
        void OnDestroy() override;

        bool ReCalculateSkeleton();

        Bone* AddBone(Bone* pParent, SR_UTILS_NS::StringAtom name, bool recalculate);
        SR_NODISCARD int32_t GetOffsetsSSBO() const noexcept;
        SR_NODISCARD int32_t GetBonesSSBO() const noexcept;
        /// Матрицы костей прошлого кадра для векторов движения; SR_ID_INVALID - векторы выключены или ещё нет кадра
        SR_NODISCARD int32_t GetPreviousBonesSSBO() const noexcept;

        SR_NODISCARD const SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4>& GetMatrices() noexcept;
        SR_NODISCARD const SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4>& GetOffsets() const noexcept;
        SR_NODISCARD Bone* GetBone(SR_UTILS_NS::StringAtom name);
        SR_NODISCARD Bone* GetAnimationBone(SR_UTILS_NS::StringAtom name);

        /// Кости в порядке обхода дерева от корня; индекс в этом списке - индекс кости в AnimationPose
        SR_NODISCARD uint16_t GetAnimationBonesCount() const noexcept { return static_cast<uint16_t>(m_animationBones.size()); }
        SR_NODISCARD uint16_t GetAnimationBoneIndex(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD const AnimationBoneHierarchy& GetBoneHierarchy() const noexcept { return m_boneHierarchy; }
        /// Локальные трансформы костей до первого применения анимации
        SR_NODISCARD const AnimationPose& GetReferencePose();
        /// Текущие локальные трансформы костей; кость без объекта - единичный трансформ
        void CapturePose(AnimationPose& pose) const;
        /// Записывает в трансформы костей компоненты позы по маске AnimationPoseComponent.
        /// Компонент, совпадающий с трансформом с точностью tolerance, не записывается
        void ApplyPose(const AnimationPose& pose, const SR_UTILS_NS::Vector<uint8_t>& animatedBones, float_t tolerance);
        SR_NODISCARD bool IsDebugEnabled() const noexcept { return m_debugEnabled; }
        SR_NODISCARD bool IsDirtyMatrices() const noexcept { return m_dirtyMatrices; }
        void SetDebugEnabled(bool enabled) { m_debugEnabled = enabled; }

        void ForEachBone(const SR_HTYPES_NS::Function<void(Bone&)>& callback);
        void ForEachTransform(const SR_HTYPES_NS::Function<void(SR_UTILS_NS::Transform&)>& callback);

        SR_NODISCARD const SR_HTYPES_NS::Ref<RenderContext>& GetRenderContext() const noexcept;
        SR_NODISCARD const SR_HTYPES_NS::Ref<Pipeline>& GetPipeline() const noexcept;

        void SetRig(const SR_UTILS_NS::ResourceRef<SkeletonRig>& rig);
        void SetRawMesh(const SR_HTYPES_NS::RawMeshHolder& rawMesh);
        const SR_HTYPES_NS::RawMeshHolder& GetSkeletonRawMesh() const;

        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }
        SR_NODISCARD const SkeletonRig* GetRig() const noexcept;

    private:
        void ReInitMeshSubscription();
        void CalculateTransforms();
        void UpdateBonesSSBO();
        void UpdatePreviousBonesSSBO(const SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4>& matrices);
        SR_NODISCARD bool IsMotionVectorsEnabled() const;
        void UpdateDebug();
        void DisableDebug();
        bool TryInitializeBonesFromMesh();
        void OnRawMeshChanged();

    private:
        /// @method @editorButton
        void SwitchDebug();
        /// @method @editorButton
        void CreateBonesHierarchy();

        SR_NODISCARD SR_HTYPES_NS::Ref<Bone>& GetRootBone() noexcept;

    private:
        SR_HTYPES_NS::FlatHashMap<Bone*, uint64_t> m_debugLines;
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, Bone*> m_bonesByName;

        SR_UTILS_NS::Vector<Bone*> m_animationBones;
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, uint16_t> m_animationBoneIndices;
        AnimationBoneHierarchy m_boneHierarchy;
        AnimationPose m_referencePose;
        SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> m_referencePoseBones;
        bool m_isReferencePoseDirty = true;

        SR_UTILS_NS::Subscription m_prepareFrameSubscription;

        bool m_debugEnabled = false;
        bool m_isNeedRecalcTransforms = true;
        bool m_multiFrameSSBOResources = true;
        mutable bool m_isBonesSSBODirty = true;
        mutable bool m_isOffsetsSSBODirty = true;

        SR_UTILS_NS::Vector<uint32_t> m_indices;
        SR_UTILS_NS::Vector<SR_HTYPES_NS::Ref<SR_UTILS_NS::Transform3D>> m_transforms;
        SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4> m_matrices;
        SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4> m_bindPoseMatrices;

        mutable SSBOInstance::Ptr m_offsetsSSBO;
        mutable std::array<SSBOInstance::Ptr, SR_MAX_FRAMES_IN_FLIGHT> m_bonesSSBO;
        mutable std::array<SSBOInstance::Ptr, SR_MAX_FRAMES_IN_FLIGHT> m_previousBonesSSBO;
        mutable SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4> m_previousMatrices;
        mutable uint32_t m_previousBonesCount = 0;
        mutable SR_HTYPES_NS::Ref<Pipeline> m_pipeline;
        mutable SR_HTYPES_NS::Ref<RenderContext> m_renderContext;
        SR_UTILS_NS::Subscription m_onRawMeshReloaded;

    private:
        /// @property
        SR_UTILS_NS::EntityRef<Skeleton> m_parent;
        /// @property @setter(SetRig)
        SR_UTILS_NS::ResourceRef<SkeletonRig> m_rig;
        /// @property @condition(!This.m_rig.IsValid())
        /// @setter(SetRawMesh)
        SR_HTYPES_NS::RawMeshHolder m_skeleton;

        /// @property @dontSave @readOnly @debugOnly
        bool m_dirtyMatrices = false;
        /// @property @dontSave @readOnly @debugOnly
        bool m_hasInvalidBones = false;

        /// @property @notNull @debugOnly @dontSave @readOnly @dontInitNull
        SR_HTYPES_NS::Ref<Bone> m_rootBone;

    };
}

#endif //SR_ENGINE_SKELETON_H
