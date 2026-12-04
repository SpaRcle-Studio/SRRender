//
// Created by Monika on 07.01.2023.
//

#ifndef SR_ENGINE_INTERPOLATION_H
#define SR_ENGINE_INTERPOLATION_H

#include <Graphics/macros.h>

#include <Utils/Common/Enumerations.h>
#include <Utils/Math/Vector3.h>

namespace SR_ANIMATIONS_NS {
    SR_ENUM_NS_CLASS_T(AnimationInterpolationFunctionType, uint8_t,
        Linear,  /// линейный переход
        Step,    /// мгновенное изменение состояния
        Smooth   /// то же что и Linear, но сглаженный
    );
}

#endif //SR_ENGINE_INTERPOLATION_H
