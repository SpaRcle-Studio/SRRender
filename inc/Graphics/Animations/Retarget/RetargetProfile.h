//
// Created by Monika on 20.06.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_RETARGET_PROFILE_H
#define SR_ENGINE_GRAPHICS_ANIMATION_RETARGET_PROFILE_H

#include <Utils/Animations/SkeletonRig.h>
#include <Graphics/Animations/AnimationChannel.h>
#include <Graphics/Animations/Skeleton.h>

namespace SR_ANIMATIONS_NS {
    struct RetargetAnimationContext;

    /// @abstract @dontScript
    class SR_GRAPHICS_DLL_API RetargetAlgorithmBase : public SR_UTILS_NS::Serializable, public SR_HTYPES_NS::RefObject<RetargetAlgorithmBase> {
        SR_STRUCT()
    public:
        using Ptr = SR_HTYPES_NS::Ref<RetargetAlgorithmBase>;

        RetargetAlgorithmBase() { }

        virtual bool Retarget(RetargetAnimationContext& context) const { return false; }

    };

    /// @abstract @dontScript
    class RetargetIKCorrectionBase : public SR_UTILS_NS::Serializable, public SR_HTYPES_NS::RefObject<RetargetIKCorrectionBase> {
        SR_STRUCT()
    public:
        using Ptr = SR_HTYPES_NS::Ref<RetargetIKCorrectionBase>;

        RetargetIKCorrectionBase() { }

        virtual void ResetState() { }
        virtual void Apply(const RetargetAnimationContext& context) const { }

    };

    /// @abstract
    class RetargetPoseRefinementBase : public SR_UTILS_NS::Serializable, public SR_HTYPES_NS::RefObject<RetargetPoseRefinementBase> {
        SR_STRUCT()
    public:
        using Ptr = SR_HTYPES_NS::Ref<RetargetPoseRefinementBase>;

        RetargetPoseRefinementBase() { }

        virtual void Refine(const RetargetAnimationContext& context) const { }

    };

    /// @dontScript
    struct RetargetProfileEmbedded : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    public:
        SR_NODISCARD static RetargetProfileEmbedded CreateDefault();

        bool operator==(const RetargetProfileEmbedded& other) const noexcept {
            return sourceRig == other.sourceRig &&
                targetRig == other.targetRig &&
                algorithm == other.algorithm &&
                IKCorrection == other.IKCorrection &&
                poseRefinement == other.poseRefinement;
        }

        bool operator!=(const RetargetProfileEmbedded& other) const noexcept {
            return !(*this == other);
        }

    public:
        /// @property @tooltip(Опционален если использовать напрямую в AnimationClip)
        SR_UTILS_NS::ResourceRef<SkeletonRig> sourceRig;
        /// @property
        SR_UTILS_NS::ResourceRef<SkeletonRig> targetRig;

        /// @property @notNull
        RetargetAlgorithmBase::Ptr algorithm;
        /// @property
        RetargetIKCorrectionBase::Ptr IKCorrection;
        /// @property
        RetargetPoseRefinementBase::Ptr poseRefinement;
    };

    /// @dontScript @extension(retargetProfile)
    class RetargetProfile : public SR_UTILS_NS::Asset {
        SR_CLASS()
    public:

    private:
        /// @property @noHeader
        RetargetProfileEmbedded m_embedded;

    };

    struct RetargetAnimationContext {
        using Channels = SR_UTILS_NS::Vector<AnimationChannel>;

        RetargetAnimationContext(const Channels& sourceChannels, const SkeletonRig& sourceRig, const SkeletonRig& targetRig)
            : sourceChannels(sourceChannels)
            , sourceRig(sourceRig)
            , targetRig(targetRig)
        { }

        /// Алгоритм проверяет между кадрами бейка и прерывает его с неудачей
        SR_NODISCARD bool IsCancelled() const noexcept { return pCancelled && pCancelled->load(std::memory_order_relaxed); }

        const RetargetProfileEmbedded* pProfile = nullptr;
        const std::atomic<bool>* pCancelled = nullptr;
        const SkeletonRig& sourceRig;
        const SkeletonRig& targetRig;
        const Channels& sourceChannels;
        /// Локальный rest костей с каналами из скелета, с которого снят клип, по именам костей rig источника.
        /// Ключи каналов абсолютны относительно этого скелета, а его rest и длины костей могут отличаться от скелета rig источника.
        /// Трансляции в единицах ключей (с масштабом трансляции клипа)
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, SR_MATH_NS::Quaternion> sourceRestRotations;
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, SR_MATH_NS::FVector3> sourceRestTranslations;

        SR_UTILS_NS::GameObject::Ptr pSourceSkeletonHierarchy;
        SR_UTILS_NS::GameObject::Ptr pTargetSkeletonHierarchy;

        SR_ANIMATIONS_NS::Skeleton::Ptr pSourceSkeleton;
        SR_ANIMATIONS_NS::Skeleton::Ptr pTargetSkeleton;

        uint32_t maxKeyFrame = 0;
        uint32_t targetKeyFramesPerChannel = 0;
        SR_UTILS_NS::Vector<AnimationChannel> targetChannels;
        SR_UTILS_NS::RawPointerHolder<KeysPool> pKeysPool;
    };

    /// Бейк делится на Prepare и Release в игровом потоке (временные иерархии GameObject подписываются на ресурсы,
    /// а подписки не потокобезопасны) и Bake, который можно выполнять в любом потоке
    class RetargetAnimationSystem : public SR_UTILS_NS::Singleton<RetargetAnimationSystem> {
        SR_REGISTER_SINGLETON(RetargetAnimationSystem)
    public:
        bool Retarget(RetargetAnimationContext& context);

        /// context.pProfile должен быть задан
        bool Prepare(RetargetAnimationContext& context) const;
        /// Бейки выполняются по одному: алгоритмы используют общие рабочие буферы. Прерванный бейк не ждёт очереди
        bool Bake(RetargetAnimationContext& context);
        void Release(RetargetAnimationContext& context) const;

    private:
        SR_NODISCARD SR_UTILS_NS::GameObject::Ptr BuildSkeletonHierarchy(const SkeletonRig& rig) const;

    private:
        std::mutex m_bakeMutex;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_RETARGET_PROFILE_H
