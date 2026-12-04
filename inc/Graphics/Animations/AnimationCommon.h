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

    struct SR_GRAPHICS_DLL_API AnimationLink : public SR_UTILS_NS::Serializable {
        SR_CLASS()
    public:
        AnimationLink() = default;

        AnimationLink(uint16_t targetNodeIndex, uint16_t targetPinIndex)
            : m_connected(true)
            , m_targetNodeIndex(targetNodeIndex)
            , m_targetPinIndex(targetPinIndex)
        { }

        SR_NODISCARD bool IsConnected() const { return m_connected; }
        SR_NODISCARD uint16_t GetTargetNodeIndex() const { return m_targetNodeIndex; }
        SR_NODISCARD uint16_t GetTargetPinIndex() const { return m_targetPinIndex; }

        bool operator==(const AnimationLink& other) const noexcept {
            return m_connected == other.m_connected &&
                m_targetNodeIndex == other.m_targetNodeIndex &&
                m_targetPinIndex == other.m_targetPinIndex;
        }

        bool operator!=(const AnimationLink& other) const noexcept {
            return !(*this == other);
        }

        void Connect(uint16_t targetNodeIndex, uint16_t targetPinIndex) {
            m_connected = true;
            m_targetNodeIndex = targetNodeIndex;
            m_targetPinIndex = targetPinIndex;
        }

        void Disconnect() {
            m_connected = false;
            m_targetNodeIndex = 0;
            m_targetPinIndex = 0;
        }

    public:
        SR_UTILS_NS::StringAtom name;

        /// @property
        bool m_connected = false;
        /// @property
        uint16_t m_targetNodeIndex = 0;
        /// @property
        uint16_t m_targetPinIndex = 0;

    };

    class AnimationParameterValues;
    class AnimationGraphNode;
    class AnimationState;
    class AnimationStateRuntime;
    class AnimationStateMachine;
    class AnimationPose;

    struct StateConditionContext {
        float_t dt = 0.f;
        const AnimationParameterValues* pParameters = nullptr;
        /// рантайм исходного стейта перехода
        const AnimationStateRuntime* pStateRuntime = nullptr;
    };
}

#endif //SR_ENGINE_ANIMATION_COMMON_H
