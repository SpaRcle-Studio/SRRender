//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_CLIP_PLAYBACK_H
#define SR_ENGINE_GRAPHICS_ANIMATION_CLIP_PLAYBACK_H

#include <Graphics/Animations/AnimationState.h>

namespace SR_ANIMATIONS_NS {
    /// Проигрывание клипа из AssetSlot: привязка каналов к костям скелета, время и сэмплинг
    class SR_GRAPHICS_DLL_API AnimationClipPlayback final {
    public:
        AnimationClipPlayback() = delete;

    public:
        /// Без позы в context.pPose только продвигает время. Время продвигается один раз за context.frame,
        /// speed умножается на скорость клипа. Поза сэмплируется во время после продвижения - то же, по которому считается прогресс.
        /// При продвижении срабатывают события клипа с весом context.weight (0 - события не собираются)
        static void Update(UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::AssetSlot& clip, float_t speed, AnimationStateLoopMode loopMode);
        static void Prepare(const UpdateContext& context, const SR_UTILS_NS::AssetSlot& clip);
        /// Каналы клипа, привязанные к костям скелета; nullptr, пока данные не готовы (runtime.isWaiting)
        /// или если привязать их нельзя (runtime.isFailed). Привязка пересобирается при пересборке скелета и смене rig
        SR_NODISCARD static const SR_UTILS_NS::Vector<AnimationChannel>* Bind(UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::AssetSlot& clip);
        /// Поза клипа во время time поверх reference pose: кости без траектории root motion, свойства;
        /// у additive-клипа - разница с его reference. Каналы - результат Bind
        static void Sample(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip,
            const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t time, AnimationPose& pose);
        /// Root motion отрезка продвижения времени from, delta в позу
        static void ExtractRootMotion(AnimationClipStateRuntime& runtime, const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t from, float_t delta, AnimationPose& pose);
        /// События отрезка продвижения времени последнего обновления
        static void CollectEvents(const UpdateContext& context, const AnimationClipStateRuntime& runtime, const AnimationClipData& clip, float_t weight);
        static void AssignClip(SR_UTILS_NS::AssetSlot& target, const SR_UTILS_NS::AssetSlot& source);

    private:
        static bool Compile(UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip,
            const SR_UTILS_NS::Vector<AnimationChannel>& channels, const SR_UTILS_NS::Vector<AnimationChannel>* pAdditiveChannels);
        static void CompileRootMotion(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip, const SR_UTILS_NS::Vector<AnimationChannel>& channels, bool isReport);
        static void CompileAdditive(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip,
            const SR_UTILS_NS::Vector<AnimationChannel>& channels, const SR_UTILS_NS::Vector<AnimationChannel>* pAdditiveChannels);
        static void AdvanceTime(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip, float_t speed, AnimationStateLoopMode loopMode);

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_CLIP_PLAYBACK_H
