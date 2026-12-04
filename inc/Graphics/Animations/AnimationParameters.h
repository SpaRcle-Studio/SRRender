//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_PARAMETERS_H
#define SR_ENGINE_GRAPHICS_ANIMATION_PARAMETERS_H

#include <Graphics/Animations/AnimationCommon.h>

#include <Utils/Types/FlatHashMap.h>

namespace SR_ANIMATIONS_NS {
    SR_ENUM_NS_CLASS_T(AnimationParameterType, uint8_t,
        Bool,
        Int,
        Float,
        Trigger
    );

    struct SR_GRAPHICS_DLL_API AnimationParameter : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    public:
        /// @property
        SR_UTILS_NS::StringAtom name;
        /// @property
        AnimationParameterType type = AnimationParameterType::Bool;
        /// @property @condition(This.type == SR_ANIMATIONS_NS::AnimationParameterType::Bool)
        bool defaultBool = false;
        /// @property @condition(This.type == SR_ANIMATIONS_NS::AnimationParameterType::Int)
        int32_t defaultInt = 0;
        /// @property @condition(This.type == SR_ANIMATIONS_NS::AnimationParameterType::Float)
        float_t defaultFloat = 0.f;

    };

    /// Значения параметров одного экземпляра графа, по индексу объявления в графе.
    /// Обращение по имени к несуществующему параметру или с другим типом игнорируется с предупреждением, один раз на имя
    class SR_GRAPHICS_DLL_API AnimationParameterValues final : public SR_UTILS_NS::NonCopyable {
    public:
        static constexpr uint32_t InvalidId = SR_UINT32_MAX;

    public:
        /// Значения параметров с тем же именем и типом сохраняются, остальные получают значение по умолчанию
        void Build(const SR_UTILS_NS::Vector<AnimationParameter>& declarations);

        SR_NODISCARD uint32_t Find(SR_UTILS_NS::StringAtom name) const;
        /// Как Find, но с предупреждением, если параметра нет или его тип другой; Trigger и Bool взаимозаменяемы
        SR_NODISCARD uint32_t FindReadable(SR_UTILS_NS::StringAtom name, AnimationParameterType type) const;
        /// Значение любого типа числом: Bool и Trigger - 0 или 1
        SR_NODISCARD float_t GetNumber(uint32_t id) const noexcept;
        /// Растёт при каждой пересборке: индексы параметров, найденные раньше, могли устареть
        SR_NODISCARD uint64_t GetGeneration() const noexcept { return m_generation; }
        SR_NODISCARD uint32_t GetCount() const noexcept { return static_cast<uint32_t>(m_values.size()); }
        SR_NODISCARD AnimationParameterType GetType(uint32_t id) const noexcept { return m_types[id]; }
        SR_NODISCARD SR_UTILS_NS::StringAtom GetName(uint32_t id) const noexcept { return m_names[id]; }

        /// Trigger читается как Bool: взведён или нет
        SR_NODISCARD SR_UTILS_NS::Optional<bool> GetBool(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD SR_UTILS_NS::Optional<int32_t> GetInt(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD SR_UTILS_NS::Optional<float_t> GetFloat(SR_UTILS_NS::StringAtom name) const;

        bool SetBool(SR_UTILS_NS::StringAtom name, bool value);
        bool SetInt(SR_UTILS_NS::StringAtom name, int32_t value);
        bool SetFloat(SR_UTILS_NS::StringAtom name, float_t value);
        bool SetTrigger(SR_UTILS_NS::StringAtom name);
        bool ResetTrigger(SR_UTILS_NS::StringAtom name);

        bool SetBool(uint32_t id, bool value);
        bool SetInt(uint32_t id, int32_t value);
        bool SetFloat(uint32_t id, float_t value);

    private:
        union Value {
            bool boolValue;
            int32_t intValue;
            float_t floatValue;
        };

        SR_NODISCARD uint32_t FindTyped(SR_UTILS_NS::StringAtom name, AnimationParameterType type) const;
        SR_NODISCARD bool IsTyped(uint32_t id, AnimationParameterType type) const;
        void ReportOnce(SR_UTILS_NS::StringAtom name, SR_UTILS_NS::StringView message) const;

    private:
        SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> m_names;
        SR_UTILS_NS::Vector<AnimationParameterType> m_types;
        SR_UTILS_NS::Vector<Value> m_values;
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, uint32_t> m_indices;
        mutable SR_HTYPES_NS::FlatHashSet<SR_UTILS_NS::StringAtom> m_reportedNames;
        /// устаревший id из скрипта приходит каждый кадр: предупреждение одно до пересборки
        mutable bool m_isInvalidIdReported = false;
        uint64_t m_generation = 0;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_PARAMETERS_H
