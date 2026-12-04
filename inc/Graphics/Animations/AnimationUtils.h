//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_UTILS_H
#define SR_ENGINE_GRAPHICS_ANIMATION_UTILS_H

#include <Graphics/Animations/Animator.h>

#include <Utils/Common/Singleton.h>
#include <Utils/TypeTraits/SRClass.h>

namespace SR_ANIMATIONS_NS {
    /// @noCopyable @noMovable
    class SR_GRAPHICS_DLL_API AnimationUtils : public SR_UTILS_NS::Singleton<AnimationUtils>, public SR_UTILS_NS::SRClass {
        SR_REGISTER_SINGLETON(AnimationUtils)
        SR_CLASS()
    public:
        /// Animator, Event Graph которого исполняется в этом потоке; пустой вне Event Graph
        /// @method @evaluate
        SR_NODISCARD SR_HTYPES_NS::Ref<Animator> GetActiveAnimator() const;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_UTILS_H
