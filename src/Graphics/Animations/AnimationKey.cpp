//
// Created by Monika on 07.01.2023.
//

#include <Graphics/Animations/AnimationKey.h>

namespace SR_ANIMATIONS_NS {
    UnionAnimationKey::UnionAnimationKey(const UnionAnimationKey& other) {
        CopyFrom(other);
    }

    UnionAnimationKey::UnionAnimationKey(UnionAnimationKey&& other) noexcept {
        MoveFrom(other);
    }

    UnionAnimationKey& UnionAnimationKey::operator=(const UnionAnimationKey& other) {
        if (this != &other) {
            CopyFrom(other);
        }
        return *this;
    }

    UnionAnimationKey& UnionAnimationKey::operator=(UnionAnimationKey&& other) noexcept {
        if (this != &other) {
            MoveFrom(other);
        }
        return *this;
    }

    void UnionAnimationKey::CopyFrom(const UnionAnimationKey& other) {
        time = other.time;
        memcpy((void*)&data, (void*)&other.data, sizeof(Data));
    }

    void UnionAnimationKey::MoveFrom(UnionAnimationKey& other) noexcept {
        time = other.time;
        memmove((void*)&data, (void*)&other.data, sizeof(Data));
    }
}
