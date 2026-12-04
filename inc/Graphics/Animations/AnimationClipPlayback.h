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
        /// speed умножается на скорость клипа. Поза сэмплируется во время после продвижения - то же, по которому считается прогресс
        static void Update(UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::AssetSlot& clip, float_t speed, AnimationStateLoopMode loopMode);
        static void Prepare(const UpdateContext& context, const SR_UTILS_NS::AssetSlot& clip);
        /// Каналы клипа, привязанные к костям скелета; nullptr, пока данные не готовы (runtime.isWaiting)
        /// или если привязать их нельзя (runtime.isFailed). Привязка пересобирается при пересборке скелета и смене rig
        SR_NODISCARD static const SR_UTILS_NS::Vector<AnimationChannel>* Bind(UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::AssetSlot& clip);
        /// Поза клипа во время time поверх reference pose; каналы - результат Bind
        static void Sample(const UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t time, AnimationPose& pose);
        static void AssignClip(SR_UTILS_NS::AssetSlot& target, const SR_UTILS_NS::AssetSlot& source);

    private:
        static bool Compile(UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip, const SR_UTILS_NS::Vector<AnimationChannel>& channels);
        static void AdvanceTime(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip, float_t speed, AnimationStateLoopMode loopMode);

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_CLIP_PLAYBACK_H
