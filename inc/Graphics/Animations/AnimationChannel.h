//
// Created by Monika on 08.01.2023.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_CHANNEL_H
#define SR_ENGINE_GRAPHICS_ANIMATION_CHANNEL_H

#include <Graphics/Animations/AnimationKey.h>
#include <Graphics/Animations/AnimationCommon.h>
#include <Graphics/Animations/AnimationCurve.h>

struct aiNodeAnim;

namespace SR_HTYPES_NS {
    class RawMesh;
}

namespace SR_ANIMATIONS_NS {
    class AnimationPose;

    class SR_GRAPHICS_DLL_API KeysPool : public SR_UTILS_NS::NonCopyable {
    public:
        KeysPool(uint32_t count);
        ~KeysPool() override;

    public:
        /// Не потокобезопасно; параллельная загрузка берёт ключи через GetKeys
        SR_NODISCARD std::span<UnionAnimationKey> AllocateUnionKeys(uint32_t count);
        /// Ключи по смещению, рассчитанному заранее; место в пуле не захватывается
        SR_NODISCARD std::span<UnionAnimationKey> GetKeys(uint32_t offset, uint32_t count) const;

    private:
        uint32_t m_count = 0;
        uint32_t m_offset = 0;
        void* m_pKeys = nullptr;

    };

    struct ExcludeBoneTransforms : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
        /// @property
        bool translation = true;
        /// @property
        bool rotation = true;
        /// @property
        bool scale = true;

    };

    SR_ENUM_NS_CLASS_T(AnimationChannelType, uint8_t,
        None,
        Translation,
        Rotation,
        Scaling
    );

    class SR_GRAPHICS_DLL_API AnimationChannel final {
        using Keys = std::span<UnionAnimationKey>;
        using Shapes = std::span<const AnimationKeyShape>;
        using Excluded = SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, ExcludeBoneTransforms>;
    public:
        ~AnimationChannel();

    public:
        /// Место каналов одного aiNodeAnim в общих массивах клипа. Рассчитывается последовательно до
        /// параллельной загрузки, чтобы порядок каналов и ключей не зависел от планировщика
        struct LoadSlot {
            const aiNodeAnim* pChannel = nullptr;
            SR_UTILS_NS::StringAtom name;
            uint32_t firstChannel = 0;
            uint32_t firstKey = 0;
            bool translation = false;
            bool rotation = false;
            bool scale = false;
        };

        struct LoadContext {
            LoadContext(SR_UTILS_NS::Vector<AnimationChannel>& chn, KeysPool& pl)
                : channels(chn)
                , pool(pl)
            { }
            SR_UTILS_NS::Vector<AnimationChannel>& channels;
            KeysPool& pool;
            float_t invTicksPerSecond = 0.f;
            float_t translationScale = 1.f;
            SR_HTYPES_NS::RawMesh* pSkeleton = nullptr;
            uint32_t meshId = SR_ID_INVALID;
        };

        /// Имя канала, начинающееся с prefixFrom, получает вместо него prefixTo; excluded ищется по новому имени
        SR_NODISCARD static LoadSlot PrepareLoad(const aiNodeAnim* pChannel, const Excluded& excluded, SR_UTILS_NS::StringView prefixFrom, SR_UTILS_NS::StringView prefixTo, uint32_t& channelsCount, uint32_t& keysCount);
        /// Вызывается параллельно для разных слотов: пишет только в свои каналы и ключи
        static void Load(const LoadSlot& slot, const LoadContext& context);

        void SetName(SR_UTILS_NS::StringAtom name);
        void SetBoneIndex(uint16_t index) { m_boneIndex = index; }

        /// hint - индекс ключа прошлого сэмплинга этого канала, ускоряет поиск при времени, идущем вперёд
        void Sample(float_t time, uint32_t& hint, AnimationPose& pose, uint16_t poseBoneIndex) const;
        /// Значение канала трансляции или масштаба
        SR_NODISCARD SR_MATH_NS::FVector3 SampleVector(float_t time, uint32_t& hint) const;
        SR_NODISCARD SR_MATH_NS::Quaternion SampleRotation(float_t time, uint32_t& hint) const;

    public:
        SR_NODISCARD const Keys& GetKeys() const { return m_keys; }
        SR_NODISCARD Keys& GetKeys() { return m_keys; }
        SR_NODISCARD AnimationChannelType GetType() const { return m_type; }

        void SetKeys(const Keys keys) { m_keys = keys; }
        /// Формы отрезков по ключам; пусто - все отрезки линейные
        void SetShapes(const Shapes shapes) { m_shapes = shapes; }
        void SetType(const AnimationChannelType type) { m_type = type; }

        SR_NODISCARD bool IsValid() const { return !m_keys.empty() && HasBoneIndex() && !m_name.empty(); }

        SR_NODISCARD SR_FORCE_INLINE SR_UTILS_NS::StringAtom GetChannelName() const noexcept { return m_name; }
        SR_NODISCARD SR_FORCE_INLINE uint16_t GetBoneIndex() const noexcept { return m_boneIndex; }
        SR_NODISCARD SR_FORCE_INLINE bool HasBoneIndex() const noexcept { return m_boneIndex != SR_UINT16_MAX; }

    private:
        /// Индекс последнего ключа со временем не больше time (0, если time раньше первого ключа)
        SR_NODISCARD uint32_t FindKey(float_t time, uint32_t hint) const;
        /// Ключ отрезка, следующий ключ (nullptr - время вне отрезков) и доля отрезка
        SR_NODISCARD const UnionAnimationKey& FindSegment(float_t time, uint32_t& hint, const UnionAnimationKey*& pNext, float_t& progress, float_t& duration) const;

    private:
        uint16_t m_boneIndex = SR_UINT16_MAX;
        SR_UTILS_NS::StringAtom m_name;
        Keys m_keys;
        Shapes m_shapes;
        AnimationChannelType m_type = AnimationChannelType::None;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_CHANNEL_H
