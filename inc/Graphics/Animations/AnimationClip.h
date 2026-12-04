//
// Created by Monika on 08.01.2023.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_CLIP_H
#define SR_ENGINE_GRAPHICS_ANIMATION_CLIP_H

#include <Graphics/Animations/Retarget/RetargetProfile.h>
#include <Graphics/Animations/AnimationChannel.h>

#include <Utils/Resources/Asset.h>
#include <Utils/Resources/ResourceRef.h>
#include <Utils/Types/IRawMeshHolder.h>

namespace SR_HTYPES_NS {
    class RawMesh;
}

namespace SR_ANIMATIONS_NS {
    class AnimationChannel;

    SR_ENUM_NS_CLASS_T(AnimationLoopMode, uint8_t,
        Loop,
        Once
    );

    struct LockTransformAxis : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
        /// @property
        SR_MATH_NS::Axis translation;
        /// @property
        SR_MATH_NS::Axis rotation;
        /// @property
        SR_MATH_NS::Axis scale;

    };

    /// @extension(animation)
    class SR_GRAPHICS_DLL_API AnimationClip : public SR_UTILS_NS::Asset {
        SR_CLASS()
        using Super = SR_UTILS_NS::Asset;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationClip>;
        using Channels = SR_UTILS_NS::Vector<AnimationChannel>;

    public:
        AnimationClip();
        ~AnimationClip() override;

    public:
        SR_NODISCARD const Channels& GetChannels(const SkeletonRig* pTargetRig) const;
        SR_NODISCARD bool IsAllowedToRevive() const override { return true; }

        SR_NODISCARD SR_UTILS_NS::StringAtom GetClipName() const noexcept;

        SR_NODISCARD float_t GetDuration() const noexcept { return m_duration; }
        SR_NODISCARD AnimationLoopMode GetLoopMode() const noexcept { return m_loopMode; }
        SR_NODISCARD float_t GetSpeed() const noexcept { return m_speed; }
        SR_NODISCARD SR_HTYPES_NS::RawMesh* GetSkeleton() const;

    protected:
        bool Unload() override;
        void OnAssetLoaded() override;
        void PostProcess();
        void DoLoadClip();

    private:
        SR_NODISCARD bool LoadChannels(SR_HTYPES_NS::RawMesh* pRawMesh, SR_UTILS_NS::StringAtom name);

    private:
        /// @property
        SR_UTILS_NS::StringAtom m_clipName;
        /// @property
        /// @customArgs(pick: enabled, filter name: Animation, relative: resources)
        /// @customArg(filter value: fbx)
        SR_UTILS_NS::Path m_clipPath;
        /// @property
        SR_UTILS_NS::ResourceRef<SkeletonRig> m_rig;
        /// @property @condition(!This.m_rig.IsValid())
        SR_HTYPES_NS::RawMeshHolder m_skeleton;
        /// @property
        SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, ExcludeBoneTransforms> m_excludedBones;
        /// @property
        SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, LockTransformAxis> m_lockedBones;
        /// @property @dontScript
        SR_UTILS_NS::Vector<RetargetProfileEmbedded> m_retargetProfiles;
        /// @property
        SR_UTILS_NS::Optional<float_t> m_startTime;
        /// @property
        AnimationLoopMode m_loopMode = AnimationLoopMode::Loop;
        /// @property @drag(0.01f)
        float_t m_speed = 1.f;
        /// @property @drag(0.001f) @tooltip(Множитель трансляции ключей при импорте: перевод единиц источника в единицы сцены)
        float_t m_translationScale = 0.01f;

        struct AnimationData {
            Channels channels;
            SR_UTILS_NS::RawPointerHolder<KeysPool> pKeysPool;
        };

        AnimationData m_data;
        mutable SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, AnimationData> m_retargetCache;
        bool m_isClipLoaded = false;

        float_t m_duration = 0.f;
        SR_UTILS_NS::ResourceRef<SR_HTYPES_NS::RawMesh> m_rawMesh;
        SR_UTILS_NS::Vector<SR_UTILS_NS::Subscription> m_rigReloadSubscriptions;
        SR_UTILS_NS::Subscription m_clipReloadSubscription;
        SR_UTILS_NS::Subscription m_skeletonReloadSubscription;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_CLIP_H
