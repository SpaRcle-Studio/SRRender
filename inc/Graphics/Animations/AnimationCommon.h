//
// Created by Monika on 23.04.2023.
//

#ifndef SR_ENGINE_ANIMATION_COMMON_H
#define SR_ENGINE_ANIMATION_COMMON_H

#include <Graphics/macros.h>

#include <ImmediateGUI/GUI/ImmediateGUI.h>

#include <Utils/Types/Time.h>
#include <Utils/Types/RefObject.h>
#include <Utils/Types/Optional.h>
#include <Utils/Common/Enumerations.h>
#include <Utils/Math/Vector3.h>
#include <Utils/Serialization/Serializable.h>
#include <Utils/Resources/AssetSlot.h>

#ifdef SR_UTILS_ASSIMP
    #include <assimp/vector3.h>
    #include <assimp/quaternion.h>
#endif

namespace SR_ANIMATIONS_NS {
    SR_ENUM_NS_CLASS_T(QuaternionBlendMode, uint8_t,
        Nlerp,
        Slerp
    );

    SR_ENUM_NS_CLASS_T(AnimationStateType, uint8_t ,
        None, Graph, Entry
    );

    SR_ENUM_NS_CLASS_T(AnimationStateConditionOperationType, uint8_t,
        Equals, Less, More, NotEquals
    );

    class AnimationParameterValues;
    class AnimationState;
    class AnimationStateRuntime;
    class AnimationStateMachine;
    class AnimationPose;
    struct UpdateContext;

    struct StateConditionContext {
        float_t dt = 0.f;
        const AnimationParameterValues* pParameters = nullptr;
        /// рантайм исходного стейта перехода
        const AnimationStateRuntime* pStateRuntime = nullptr;
        /// обновление машины, в котором проверяются переходы: в нём считается граф правила; nullptr - правила не выполняются
        UpdateContext* pUpdate = nullptr;
    };
}

#endif //SR_ENGINE_ANIMATION_COMMON_H
