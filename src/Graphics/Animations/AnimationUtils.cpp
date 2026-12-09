//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationUtils.h>

#include <Utils/Flux/Runtime/FluxRuntime.h>

#include <Codegen/AnimationUtils.generated.hpp>

namespace SR_ANIMATIONS_NS {
    SR_HTYPES_NS::Ref<Animator> AnimationUtils::GetActiveAnimator() const {
        auto&& pRuntime = SR_FLUX_NS::FluxRuntime::GetCurrent();
        return pRuntime ? SR_HTYPES_NS::Ref<Animator>(dynamic_cast<Animator*>(pRuntime->GetOwner())) : SR_HTYPES_NS::Ref<Animator>();
    }
}
