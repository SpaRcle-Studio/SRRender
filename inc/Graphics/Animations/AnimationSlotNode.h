//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_SLOT_NODE_H
#define SR_ENGINE_GRAPHICS_ANIMATION_SLOT_NODE_H

#include <Graphics/Animations/AnimationPoseNode.h>
#include <Graphics/Animations/AnimationBoneMask.h>
#include <Graphics/Animations/AnimationState.h>

namespace SR_ANIMATIONS_NS {
    class SR_GRAPHICS_DLL_API AnimationSlotRuntime final : public AnimationNodeRuntime {
    public:
        AnimationSlotRuntime();

    public:
        void Reset() override;

    public:
        SR_UTILS_NS::AssetSlot clip;
        AnimationClipStateRuntime playback;
        AnimationBoneMaskCache mask;
        float_t weight = 0.f;
        float_t elapsed = 0.f;
        float_t stopElapsed = 0.f;
        bool isPlaying = false;
        bool isStopping = false;

    };

    /// Проигрывает поверх входной позы клип, запущенный из кода (Animator::PlayOneShot), с плавным входом и выходом.
    /// Без запущенного клипа отдаёт вход без изменений
    /// @category(Pose)
    class SR_GRAPHICS_DLL_API AnimationSlotNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Slot"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        bool Play(AnimationSlotRuntime& runtime, const SR_UTILS_NS::Path& clipPath) const;
        void Stop(AnimationSlotRuntime& runtime) const;

        SR_NODISCARD SR_UTILS_NS::StringAtom GetSlotName() const noexcept { return m_slotName; }
        void SetSlotName(SR_UTILS_NS::StringAtom name) noexcept { m_slotName = name; }

    private:
        /// @property @tooltip(Имя, по которому Animator::PlayOneShot находит слот)
        SR_UTILS_NS::StringAtom m_slotName = "Default";
        /// @property @onChanged(MarkGraphDirty) @tooltip(Кости, на которые действует клип слота; пустая маска - все кости)
        AnimationBoneMask m_boneMask;
        /// @property @drag(0.01f) @range(0.f, 10.f) @tooltip(Время входа в секундах)
        float_t m_blendIn = 0.2f;
        /// @property @drag(0.01f) @range(0.f, 10.f) @tooltip(Время выхода в секундах, в том числе при Stop)
        float_t m_blendOut = 0.2f;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_SLOT_NODE_H
