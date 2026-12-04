//
// Created by Monika on 07.01.2023.
//

#ifndef SR_ENGINE_ANIMATIONKEY_H
#define SR_ENGINE_ANIMATIONKEY_H

#include <Graphics/macros.h>

#include <Utils/Math/Vector3.h>
#include <Utils/Math/Quaternion.h>

namespace SR_ANIMATIONS_NS {
    struct SR_GRAPHICS_DLL_API UnionAnimationKey final {
        UnionAnimationKey() = default;
        ~UnionAnimationKey() = default;

        UnionAnimationKey(const UnionAnimationKey& other);
        UnionAnimationKey(UnionAnimationKey&& other) noexcept;

        UnionAnimationKey& operator=(const UnionAnimationKey& other);
        UnionAnimationKey& operator=(UnionAnimationKey&& other) noexcept;

        void CopyFrom(const UnionAnimationKey& other);
        void MoveFrom(UnionAnimationKey& other) noexcept;

    public:
        float_t time = 0.f;
        union Data {
            SR_MATH_NS::FVector3 translation;
            SR_MATH_NS::Quaternion rotation;
            SR_MATH_NS::FVector3 scaling;

            Data() { }
            ~Data() { }
        } data;

    };
}

#endif //SR_ENGINE_ANIMATIONKEY_H
