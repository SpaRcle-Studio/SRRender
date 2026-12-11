//
// Created by Monika on 11.12.2026.
//

#include <Graphics/Animations/AnimationClipEvents.h>

#include <Codegen/AnimationClipEvents.generated.hpp>

namespace SR_ANIMATIONS_NS {
    void AnimationSyncTrack::Clear() {
        m_phases.clear();
        m_names.clear();
    }

    void AnimationSyncTrack::Build(const SR_UTILS_NS::Vector<AnimationSyncMarker>& markers, float_t duration) {
        Clear();

        if (duration <= 0.f) {
            return;
        }

        for (auto&& marker : markers) {
            if (marker.name.empty()) {
                continue;
            }

            const float_t phase = AnimationClipEventsUtils::WrapPhase(marker.time / duration);

            uint32_t index = static_cast<uint32_t>(m_phases.size());
            while (index > 0 && m_phases[index - 1] > phase) {
                --index;
            }

            m_phases.insert(m_phases.begin() + index, phase);
            m_names.insert(m_names.begin() + index, marker.name);
        }
    }

    float_t AnimationSyncTrack::GetSpan(uint32_t index) const {
        const auto count = static_cast<uint32_t>(m_phases.size());
        if (count < 2) {
            return 1.f;
        }

        const float_t span = AnimationClipEventsUtils::WrapPhase(m_phases[(index + 1) % count] - m_phases[index]);
        return span > 0.f ? span : 1.f;
    }

    AnimationSyncPosition AnimationSyncTrack::GetPosition(float_t phase) const {
        AnimationSyncPosition position;
        position.phase = phase;

        const auto count = static_cast<uint32_t>(m_phases.size());
        if (count == 0) {
            return position;
        }

        uint32_t index = count - 1;
        for (uint32_t i = 0; i < count; ++i) {
            if (m_phases[i] > phase) {
                break;
            }
            index = i;
        }

        position.previous = m_names[index];
        position.next = m_names[(index + 1) % count];
        position.fraction = SR_CLAMP01(AnimationClipEventsUtils::WrapPhase(phase - m_phases[index]) / GetSpan(index));

        return position;
    }

    bool AnimationSyncTrack::FindPhase(const AnimationSyncPosition& position, float_t current, float_t& phase) const {
        if (position.previous.empty() || m_phases.empty()) {
            return false;
        }

        const auto count = static_cast<uint32_t>(m_phases.size());
        float_t bestDistance = SR_FLOAT_MAX;

        for (uint32_t i = 0; i < count; ++i) {
            if (m_names[i] != position.previous || m_names[(i + 1) % count] != position.next) {
                continue;
            }

            const float_t candidate = AnimationClipEventsUtils::WrapPhase(m_phases[i] + position.fraction * GetSpan(i));
            const float_t distance = SR_ABS(AnimationClipEventsUtils::PhaseDelta(current, candidate, 0.f));
            if (distance < bestDistance) {
                bestDistance = distance;
                phase = candidate;
            }
        }

        return bestDistance < SR_FLOAT_MAX;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    float_t AnimationClipEventsUtils::WrapPhase(float_t phase) noexcept {
        const float_t wrapped = phase - std::floor(phase);
        return wrapped >= 1.f ? 0.f : wrapped;
    }

    float_t AnimationClipEventsUtils::PhaseDelta(float_t from, float_t to, float_t direction) noexcept {
        const float_t forward = WrapPhase(to - from);

        if (direction > 0.f) {
            return forward;
        }

        if (direction < 0.f) {
            return forward > 0.f ? forward - 1.f : 0.f;
        }

        return forward > 0.5f ? forward - 1.f : forward;
    }

    void AnimationClipEventsUtils::CollectInterval(const SR_UTILS_NS::Vector<AnimationClipEvent>& events, float_t begin, float_t end, bool includeBegin, bool includeEnd,
        float_t weight, SR_UTILS_NS::Vector<AnimationEvent>& output
    ) {
        for (auto&& event : events) {
            if (event.name.empty() || weight < event.minWeight) {
                continue;
            }

            const bool isAfterBegin = includeBegin ? event.time >= begin : event.time > begin;
            const bool isBeforeEnd = includeEnd ? event.time <= end : event.time < end;
            if (!isAfterBegin || !isBeforeEnd) {
                continue;
            }

            auto&& fired = output.emplace_back();
            fired.name = event.name;
            fired.payload = event.payload;
            fired.weight = weight;
        }
    }

    void AnimationClipEventsUtils::Collect(const SR_UTILS_NS::Vector<AnimationClipEvent>& events, float_t from, float_t delta, float_t duration, bool isLooping,
        float_t weight, SR_UTILS_NS::Vector<AnimationEvent>& output
    ) {
        if (events.empty() || weight <= 0.f || duration <= 0.f || SR_EQUALS(delta, 0.f)) {
            return;
        }

        const float_t distance = SR_MIN(SR_ABS(delta), duration);
        from = SR_CLAMP(from, 0.f, duration);

        if (delta > 0.f) {
            const float_t end = from + distance;

            if (!isLooping) {
                if (from >= duration) {
                    return;
                }
                CollectInterval(events, from, SR_MIN(end, duration), true, end >= duration, weight, output);
                return;
            }

            if (end < duration) {
                CollectInterval(events, from, end, true, false, weight, output);
                return;
            }

            CollectInterval(events, from, duration, true, true, weight, output);
            CollectInterval(events, 0.f, end - duration, true, false, weight, output);
            return;
        }

        const float_t end = from - distance;

        if (!isLooping) {
            if (from <= 0.f) {
                return;
            }
            CollectInterval(events, SR_MAX(end, 0.f), from, end <= 0.f, true, weight, output);
            return;
        }

        /// точка остановки не входит в отрезок: событие в 0 при остановке ровно в 0 сработает следующим шагом как начало
        if (end >= 0.f) {
            CollectInterval(events, end, from, false, true, weight, output);
            return;
        }

        CollectInterval(events, 0.f, from, true, true, weight, output);
        CollectInterval(events, duration + end, duration, false, false, weight, output);
    }
}
