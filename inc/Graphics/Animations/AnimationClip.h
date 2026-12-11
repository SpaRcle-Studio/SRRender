//
// Created by Monika on 08.01.2023.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_CLIP_H
#define SR_ENGINE_GRAPHICS_ANIMATION_CLIP_H

#include <Graphics/Animations/Retarget/RetargetProfile.h>
#include <Graphics/Animations/AnimationChannel.h>
#include <Graphics/Animations/AnimationClipEvents.h>
#include <Graphics/Animations/AnimationPropertyBinding.h>
#include <Graphics/Animations/AnimationRootMotion.h>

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

    /// Imported - ключи костей из FBX с настройками импорта, Authored - из ключей клипа (Bone Tracks)
    SR_ENUM_NS_CLASS_T(AnimationClipSource, uint8_t,
        Imported,
        Authored
    );

    /// Поза, относительно которой клип становится additive: первый кадр этого клипа или кадр другого клипа
    SR_ENUM_NS_CLASS_T(AnimationAdditiveReference, uint8_t,
        None,
        FirstFrame,
        Clip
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

        SR_NODISCARD AnimationClipSource GetSource() const noexcept { return m_source; }
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationBoneTrack>& GetBoneTracks() const noexcept { return m_boneTracks; }
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationPropertyCurve>& GetPropertyCurves() const noexcept { return m_propertyCurves; }
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationClipEvent>& GetEvents() const noexcept { return m_events; }
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationSyncMarker>& GetSyncMarkers() const noexcept { return m_syncMarkers; }
        SR_NODISCARD AnimationRootMotionMode GetRootMotionMode() const noexcept { return m_rootMotion; }
        SR_NODISCARD bool IsRootMotionRotation() const noexcept { return m_rootMotionRotation; }
        SR_NODISCARD SR_UTILS_NS::StringAtom GetRootMotionBone() const noexcept { return m_rootMotionBone; }
        SR_NODISCARD bool HasRootMotion() const noexcept { return m_rootMotion != AnimationRootMotionMode::None || m_rootMotionRotation; }
        SR_NODISCARD AnimationAdditiveReference GetAdditiveReference() const noexcept { return m_additiveReference; }
        SR_NODISCARD const SR_UTILS_NS::AssetSlot& GetAdditiveClip() const noexcept { return m_additiveClip; }
        SR_NODISCARD float_t GetAdditiveTime() const noexcept { return m_additiveTime; }
        /// Последний ключ кривых свойств; длительность клипа - наибольшее из него и последних ключей каналов
        SR_NODISCARD float_t GetCurvesDuration() const noexcept { return m_curvesDuration; }

        void SetSource(AnimationClipSource source);
        void SetBoneTracks(SR_UTILS_NS::Vector<AnimationBoneTrack> tracks);
        void SetPropertyCurves(SR_UTILS_NS::Vector<AnimationPropertyCurve> curves);
        void SetEvents(SR_UTILS_NS::Vector<AnimationClipEvent> events) { m_events = std::move(events); }
        void SetSyncMarkers(SR_UTILS_NS::Vector<AnimationSyncMarker> markers);
        void SetRootMotion(AnimationRootMotionMode mode, bool isRotation, SR_UTILS_NS::StringAtom bone);
        void SetAdditive(AnimationAdditiveReference reference, float_t time);

        /// Правка на месте (редактор клипа); после правки - MarkEdited. Ключи редактор держит отсортированными сам
        SR_NODISCARD SR_UTILS_NS::Vector<AnimationBoneTrack>& GetBoneTracksMutable() noexcept { return m_boneTracks; }
        SR_NODISCARD SR_UTILS_NS::Vector<AnimationPropertyCurve>& GetPropertyCurvesMutable() noexcept { return m_propertyCurves; }
        SR_NODISCARD SR_UTILS_NS::Vector<AnimationClipEvent>& GetEventsMutable() noexcept { return m_events; }
        SR_NODISCARD SR_UTILS_NS::Vector<AnimationSyncMarker>& GetSyncMarkersMutable() noexcept { return m_syncMarkers; }
        /// isBoneTracks - изменены ключи костей: каналы authored-клипа перестраиваются
        void MarkEdited(bool isBoneTracks);
        /// Длительность клипа по загруженным каналам и кривым свойств
        SR_NODISCARD float_t GetDuration() const;

        void Preload() const;

        /// Ключи костей, загруженные из FBX (с настройками импорта), становятся ключами клипа; источник переключается на Authored.
        /// Ссылка на FBX и настройки импорта остаются: Imported возвращает исходные ключи
        /// @method @editorButton @condition(This.CanMakeEditable())
        void MakeEditable();
        SR_NODISCARD bool CanMakeEditable() const noexcept { return m_source == AnimationClipSource::Imported && !m_clipPath.empty(); }

    private:
        struct AnimationData {
            Channels channels;
            SR_UTILS_NS::RawPointerHolder<KeysPool> pKeysPool;
            /// формы ключей authored-каналов, каналы ссылаются на них
            SR_UTILS_NS::Vector<AnimationKeyShape> shapes;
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
        /// Привязки каналов и кривых к объектам устаревают, каналы не перезагружаются
        void MarkBindingDirty();
        void LoadClip();
        void BuildAuthoredChannels();
        void UpdateCurvesDuration();
        /// Rest костей скелета, с которого сняты ключи: из ключей клипа или из узлов FBX
        void CollectSourceRest(SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, SR_MATH_NS::FVector3>& translations,
            SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, SR_MATH_NS::Quaternion>& rotations) const;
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

        /// @property @onChanged(MarkDirty) @tooltip(Imported - ключи костей из FBX, Authored - Bone Tracks. Настройки импорта на Authored не действуют)
        AnimationClipSource m_source = AnimationClipSource::Imported;
        /// @property @onChanged(MarkDirty) @debugOnly
        SR_UTILS_NS::Vector<AnimationBoneTrack> m_boneTracks;
        /// @property @onChanged(MarkBindingDirty)
        SR_UTILS_NS::Vector<AnimationPropertyCurve> m_propertyCurves;
        /// @property
        SR_UTILS_NS::Vector<AnimationClipEvent> m_events;
        /// @property @onChanged(MarkBindingDirty) @tooltip(Метки фаз шага: клипы группы синхронизации и точки blend space выравниваются по одинаковым парам соседних меток)
        SR_UTILS_NS::Vector<AnimationSyncMarker> m_syncMarkers;
        /// @property @onChanged(MarkBindingDirty) @group(Root Motion)
        AnimationRootMotionMode m_rootMotion = AnimationRootMotionMode::None;
        /// @property @onChanged(MarkBindingDirty) @group(Root Motion) @tooltip(Поворот кости вокруг оси Y объекта переносится на объект)
        bool m_rootMotionRotation = false;
        /// @property @onChanged(MarkBindingDirty) @group(Root Motion) @tooltip(Кость скелета или гуманоидная кость rig, движение которой переносится на объект)
        SR_UTILS_NS::StringAtom m_rootMotionBone = "Hips";
        /// @property @onChanged(MarkBindingDirty) @group(Additive) @tooltip(Клип отдаёт разницу с позой этого кадра: его подключают к Apply Additive)
        AnimationAdditiveReference m_additiveReference = AnimationAdditiveReference::None;
        /// @property @onChanged(MarkBindingDirty) @group(Additive) @hideAssetData
        SR_UTILS_NS::AssetSlot m_additiveClip;
        /// @property @onChanged(MarkBindingDirty) @group(Additive) @drag(0.01f) @tooltip(Время кадра клипа Additive Clip в секундах)
        float_t m_additiveTime = 0.f;

        AnimationData m_data;
        float_t m_curvesDuration = 0.f;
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
