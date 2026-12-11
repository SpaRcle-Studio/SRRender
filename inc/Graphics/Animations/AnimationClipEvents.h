//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_CLIP_EVENTS_H
#define SR_ENGINE_GRAPHICS_ANIMATION_CLIP_EVENTS_H

#include <Graphics/Animations/AnimationCommon.h>

namespace SR_ANIMATIONS_NS {
    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationClipEvent : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property @drag(0.01f) @tooltip(Время в секундах от начала клипа)
        float_t time = 0.f;
        /// @property
        SR_UTILS_NS::StringAtom name;
        /// @property
        SR_UTILS_NS::StringAtom payload;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Событие не срабатывает, если вес клипа в позе меньше)
        float_t minWeight = 0.f;
    };

    /// Сработавшее событие клипа
    struct AnimationEvent {
        SR_UTILS_NS::StringAtom name;
        SR_UTILS_NS::StringAtom payload;
        float_t weight = 0.f;
    };

    /// Метка фазы шага (например, касание стопы). Клипы группы синхронизации выравниваются по одинаковым парам соседних меток
    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationSyncMarker : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property @drag(0.01f) @tooltip(Время в секундах от начала клипа)
        float_t time = 0.f;
        /// @property
        SR_UTILS_NS::StringAtom name;
    };

    /// Позиция в цикле: нормализованная фаза и, если у клипа есть метки, отрезок между соседними метками и доля в нём
    struct AnimationSyncPosition {
        float_t phase = 0.f;
        /// пусто - позиция без меток, сопоставляется только по фазе
        SR_UTILS_NS::StringAtom previous;
        SR_UTILS_NS::StringAtom next;
        float_t fraction = 0.f;
    };

    /// Продвижение лидера группы синхронизации за кадр
    struct AnimationSyncRange {
        AnimationSyncPosition from;
        AnimationSyncPosition to;
        /// продвижение нормализованной фазы без заворачивания, знак - направление
        float_t delta = 0.f;
    };

    /// Метки клипа в нормализованном времени, отсортированные по фазе
    class SR_GRAPHICS_DLL_API AnimationSyncTrack final {
    public:
        void Build(const SR_UTILS_NS::Vector<AnimationSyncMarker>& markers, float_t duration);
        void Clear();

        SR_NODISCARD bool IsEmpty() const noexcept { return m_phases.empty(); }
        SR_NODISCARD uint32_t GetCount() const noexcept { return static_cast<uint32_t>(m_phases.size()); }

        /// phase в [0, 1)
        SR_NODISCARD AnimationSyncPosition GetPosition(float_t phase) const;
        /// Фаза этого клипа, соответствующая позиции другого, ближайшая по циклу к current.
        /// false - позиция без меток или такой пары соседних меток нет
        SR_NODISCARD bool FindPhase(const AnimationSyncPosition& position, float_t current, float_t& phase) const;

    private:
        SR_NODISCARD float_t GetSpan(uint32_t index) const;

    private:
        SR_UTILS_NS::Vector<float_t> m_phases;
        SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> m_names;

    };

    class SR_GRAPHICS_DLL_API AnimationClipEventsUtils final {
    public:
        AnimationClipEventsUtils() = delete;

    public:
        /// События отрезка продвижения времени [from, from + delta) (назад - (from + delta, from]) с заворачиванием цикла.
        /// Без повтора время ограничено [0, duration], и событие в конце клипа срабатывает при его достижении.
        /// Каждое событие срабатывает не больше раза за вызов
        static void Collect(const SR_UTILS_NS::Vector<AnimationClipEvent>& events, float_t from, float_t delta, float_t duration, bool isLooping,
            float_t weight, SR_UTILS_NS::Vector<AnimationEvent>& output);

        /// Фаза в [0, 1)
        SR_NODISCARD static float_t WrapPhase(float_t phase) noexcept;
        /// Разность фаз to - from, приведённая к направлению direction (0 - кратчайшая)
        SR_NODISCARD static float_t PhaseDelta(float_t from, float_t to, float_t direction) noexcept;

    private:
        static void CollectInterval(const SR_UTILS_NS::Vector<AnimationClipEvent>& events, float_t begin, float_t end, bool includeBegin, bool includeEnd,
            float_t weight, SR_UTILS_NS::Vector<AnimationEvent>& output);

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_CLIP_EVENTS_H
