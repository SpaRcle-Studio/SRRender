//
// Created by Monika on 08.01.2023.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_CLIP_H
#define SR_ENGINE_GRAPHICS_ANIMATION_CLIP_H

#include <Graphics/Animations/Retarget/RetargetProfile.h>
#include <Graphics/Animations/AnimationChannel.h>

#include <Utils/Resources/DataAsset.h>
#include <Utils/Resources/ResourceRef.h>
#include <Utils/Types/IRawMeshHolder.h>
#include <Utils/TaskManager/TaskManager.h>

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

    /// Настройки клипа и каналы, загруженные из источника. Хранится в файле .animation (AnimationClip)
    /// или встроенной во владельца (AssetSlot); каналы у каждого объекта данных свои.
    /// @dontScript
    class SR_GRAPHICS_DLL_API AnimationClipData final : public SR_UTILS_NS::AssetData {
        SR_CLASS()
        using Super = SR_UTILS_NS::AssetData;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationClipData>;
        using Channels = SR_UTILS_NS::Vector<AnimationChannel>;

    public:
        AnimationClipData();
        ~AnimationClipData() override;

    public:
        void OnPostLoad() override;

        /// Каналы загружаются при первом обращении и после изменения настроек источника.
        /// nullptr, пока FBX источника грузится или каналы бейкаются под чужой rig в фоне. Вызывать из игрового потока
        SR_NODISCARD const Channels* GetChannels(const SkeletonRig* pTargetRig) const;
        /// Меняется при перезагрузке каналов и сбросе ретаргета: построенные по каналам привязки к костям устаревают
        SR_NODISCARD uint64_t GetRevision() const noexcept { return m_revision; }
        /// true один раз на ревизию и набор каналов: ошибки привязки каналов к костям пишутся в лог однократно для всех экземпляров
        SR_NODISCARD bool TryMarkBindingReported(const Channels& channels) const noexcept;

        SR_NODISCARD SR_UTILS_NS::StringAtom GetClipName() const noexcept { return m_clipName; }
        SR_NODISCARD AnimationLoopMode GetLoopMode() const noexcept { return m_loopMode; }
        SR_NODISCARD float_t GetSpeed() const noexcept { return m_speed; }
        SR_NODISCARD SR_HTYPES_NS::RawMesh* GetSkeleton() const;

        void Preload() const;

    private:
        struct AnimationData {
            Channels channels;
            SR_UTILS_NS::RawPointerHolder<KeysPool> pKeysPool;
        };

        struct RetargetBake : public SR_UTILS_NS::NonCopyable {
            RetargetBake(const Channels& sourceChannels, const SR_HTYPES_NS::Ref<SkeletonRig>& pSourceRig, const SR_HTYPES_NS::Ref<SkeletonRig>& pTargetRig)
                : sourceRig(pSourceRig)
                , targetRig(pTargetRig)
                , context(sourceChannels, *pSourceRig, *pTargetRig)
            {
                context.pCancelled = &isCancelled;
            }

            /// удерживают rig, на которые ссылается context
            SR_UTILS_NS::ResourceRef<SkeletonRig> sourceRig;
            SR_UTILS_NS::ResourceRef<SkeletonRig> targetRig;
            /// копия профиля клипа: фоновая задача меняет состояние IK-коррекции, а инспектор правит оригинал
            RetargetProfileEmbedded profile;
            RetargetAnimationContext context;
            uint64_t taskId = 0;
            std::atomic<bool> isDone = false;
            std::atomic<bool> isCancelled = false;
            bool isSuccess = false;
        };

        struct RigSubscriptions {
            SR_UTILS_NS::Subscription rigReloadBegin;
            SR_UTILS_NS::Subscription rigReloadDone;
            SR_UTILS_NS::Subscription skeletonReloadBegin;
            SR_UTILS_NS::Subscription skeletonReloadDone;
        };

    private:
        void MarkDirty();
        void LoadClip();
        void UnloadClip();
        void ResetRetargetCache();
        void PostProcess();

        void StartRetargetBake(SR_UTILS_NS::StringAtom targetRigName, const SR_HTYPES_NS::Ref<SkeletonRig>& pSourceRig, const SkeletonRig& targetRig) const;
        void FinishRetargetBake(SR_UTILS_NS::StringAtom targetRigName, RetargetBake& bake) const;
        /// Прерывает фоновые бейки и дожидается их: они читают каналы источника, rig и их скелеты
        void CancelRetargetBakes() const;
        /// До перезагрузки rig или его скелета бейки прерываются, после - кэш ретаргета сбрасывается
        void SubscribeRigReload(SkeletonRig& rig);

        SR_NODISCARD bool LoadChannels(SR_HTYPES_NS::RawMesh* pRawMesh, SR_UTILS_NS::StringAtom name);

    private:
        /// @property @onChanged(MarkDirty)
        SR_UTILS_NS::StringAtom m_clipName;
        /// @property @onChanged(MarkDirty)
        /// @customArgs(pick: enabled, filter name: Animation, relative: resources)
        /// @customArg(filter value: fbx)
        SR_UTILS_NS::Path m_clipPath;
        /// @property @onChanged(MarkDirty)
        SR_UTILS_NS::ResourceRef<SkeletonRig> m_rig;
        /// @property @onChanged(MarkDirty) @condition(!This.m_rig.IsValid())
        SR_HTYPES_NS::RawMeshHolder m_skeleton;
        /// @property @onChanged(MarkDirty) @tooltip(Префикс имён костей в файле, который при загрузке заменяется на Bone Prefix To)
        SR_UTILS_NS::StringAtom m_bonePrefixFrom;
        /// @property @onChanged(MarkDirty)
        SR_UTILS_NS::StringAtom m_bonePrefixTo;
        /// @property @onChanged(MarkDirty)
        SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, ExcludeBoneTransforms> m_excludedBones;
        /// @property @onChanged(MarkDirty)
        SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, LockTransformAxis> m_lockedBones;
        /// @property @onChanged(ResetRetargetCache) @dontScript
        SR_UTILS_NS::Vector<RetargetProfileEmbedded> m_retargetProfiles;
        /// @property @onChanged(MarkDirty)
        SR_UTILS_NS::Optional<float_t> m_startTime;
        /// @property
        AnimationLoopMode m_loopMode = AnimationLoopMode::Loop;
        /// @property @drag(0.01f)
        float_t m_speed = 1.f;
        /// @property @onChanged(MarkDirty) @drag(0.001f) @tooltip(Множитель трансляции ключей при импорте: перевод единиц источника в единицы сцены)
        float_t m_translationScale = 0.01f;

        AnimationData m_data;
        mutable SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, AnimationData> m_retargetCache;
        mutable SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, SR_UTILS_NS::RawPointerHolder<RetargetBake>> m_retargetBakes;

        uint64_t m_revision = 0;
        mutable uint64_t m_reportedBindingRevision = SR_UINT64_MAX;
        mutable const Channels* m_pReportedBindingChannels = nullptr;
        bool m_isDirty = true;
        bool m_isSourceLoading = false;

        SR_UTILS_NS::ResourceRef<SR_HTYPES_NS::RawMesh> m_rawMesh;
        /// по id rig
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, RigSubscriptions> m_rigReloadSubscriptions;
        SR_UTILS_NS::Subscription m_clipReloadSubscription;
        SR_UTILS_NS::Subscription m_skeletonReloadSubscription;

    };

    /// @extension(animation)
    class SR_GRAPHICS_DLL_API AnimationClip final : public SR_UTILS_NS::DataAsset {
        SR_CLASS()
        using Super = SR_UTILS_NS::DataAsset;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationClip>;

    public:
        SR_NODISCARD bool IsAllowedToRevive() const override { return true; }
        SR_NODISCARD AnimationClipData* GetClip() const;

    protected:
        void OnAssetLoaded() override;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_CLIP_H
