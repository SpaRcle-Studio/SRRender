//
// Created by Monika on 01.05.2023.
//

#include <Graphics/Animations/AnimationChannel.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Utils/Types/RawMesh.h>
#include <Utils/Memory/Allocator.h>

#ifdef SR_UTILS_ASSIMP
    #include <assimp/anim.h>
#endif

#include <Codegen/AnimationChannel.generated.hpp>

namespace SR_ANIMATIONS_NS {
    KeysPool::KeysPool(const uint32_t count) {
        m_count = count;
        if (m_count > 0) {
            m_pKeys = SRMalloc(sizeof(UnionAnimationKey) * count);
        }
    }

    KeysPool::~KeysPool() {
        if (m_pKeys) {
            SRFree(m_pKeys);
        }
    }

    std::span<UnionAnimationKey> KeysPool::AllocateUnionKeys(uint32_t count) {
        if (count > m_count - m_offset) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("KeysPool::AllocateUnionKeys() : pool overflow!");
            return {};
        }
        const uint32_t offset = m_offset;
        m_offset += count;
        return { reinterpret_cast<UnionAnimationKey*>(static_cast<char*>(m_pKeys) + (offset * sizeof(UnionAnimationKey))), count };
    }

    std::span<UnionAnimationKey> KeysPool::GetKeys(uint32_t offset, uint32_t count) const {
        if (offset > m_count || count > m_count - offset) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("KeysPool::GetKeys() : out of range!");
            return {};
        }
        return { reinterpret_cast<UnionAnimationKey*>(static_cast<char*>(m_pKeys) + (offset * sizeof(UnionAnimationKey))), count };
    }

    AnimationChannel::~AnimationChannel() = default;

    uint32_t AnimationChannel::FindKey(float_t time, uint32_t hint) const {
        const auto count = static_cast<uint32_t>(m_keys.size());
        const UnionAnimationKey* pKeys = m_keys.data();

        uint32_t low = hint < count ? hint : 0;
        uint32_t high = count;

        if (pKeys[low].time > time) {
            if (low == 0 || pKeys[0].time > time) {
                return 0;
            }
            if (pKeys[low - 1].time <= time) {
                return low - 1;
            }
            high = low;
            low = 0;
        }
        else {
            for (uint32_t step = 0; step < 4; ++step) {
                if (low + 1 >= count || pKeys[low + 1].time > time) {
                    return low;
                }
                ++low;
            }
        }

        while (high - low > 1) {
            const uint32_t middle = low + (high - low) / 2;
            if (pKeys[middle].time <= time) {
                low = middle;
            }
            else {
                high = middle;
            }
        }

        return low;
    }

    const UnionAnimationKey& AnimationChannel::FindSegment(float_t time, uint32_t& hint, const UnionAnimationKey*& pNext, float_t& progress, float_t& duration) const {
        const auto count = static_cast<uint32_t>(m_keys.size());

        const uint32_t index = FindKey(time, hint);
        hint = index;

        const UnionAnimationKey& key = m_keys[index];
        pNext = nullptr;
        progress = 0.f;
        duration = 0.f;

        if (index + 1 < count && time > key.time) {
            pNext = &m_keys[index + 1];
            duration = pNext->time - key.time;
            if (duration > 0.f) {
                progress = SR_CLAMP01((time - key.time) / duration);
            }
        }

        return key;
    }

    SR_MATH_NS::FVector3 AnimationChannel::SampleVector(float_t time, uint32_t& hint) const {
        if (m_keys.empty()) SR_UNLIKELY_ATTRIBUTE {
            return m_type == AnimationChannelType::Scaling ? SR_MATH_NS::FVector3::One() : SR_MATH_NS::FVector3::Zero();
        }

        const UnionAnimationKey* pNext = nullptr;
        float_t progress = 0.f;
        float_t duration = 0.f;
        auto&& key = FindSegment(time, hint, pNext, progress, duration);

        const SR_MATH_NS::FVector3& value = m_type == AnimationChannelType::Scaling ? key.data.scaling : key.data.translation;
        if (!pNext) {
            return value;
        }

        const SR_MATH_NS::FVector3& nextValue = m_type == AnimationChannelType::Scaling ? pNext->data.scaling : pNext->data.translation;

        if (m_shapes.size() == m_keys.size()) {
            auto&& shape = m_shapes[hint];
            auto&& nextShape = m_shapes[hint + 1];

            switch (shape.interpolation) {
                case AnimationInterpolation::Constant:
                    return value;
                case AnimationInterpolation::Cubic:
                case AnimationInterpolation::Auto: {
                    SR_MATH_NS::FVector3 result;
                    for (uint8_t axis = 0; axis < 3; ++axis) {
                        result[axis] = AnimationCurveUtils::Hermite(value[axis], shape.outTangent[axis], nextValue[axis], nextShape.inTangent[axis], progress, duration);
                    }
                    return result;
                }
                default:
                    break;
            }
        }

        return value.Lerp(nextValue, progress);
    }

    SR_MATH_NS::Quaternion AnimationChannel::SampleRotation(float_t time, uint32_t& hint) const {
        if (m_keys.empty()) SR_UNLIKELY_ATTRIBUTE {
            return SR_MATH_NS::Quaternion::Identity();
        }

        const UnionAnimationKey* pNext = nullptr;
        float_t progress = 0.f;
        float_t duration = 0.f;
        auto&& key = FindSegment(time, hint, pNext, progress, duration);

        if (!pNext) {
            return key.data.rotation;
        }

        if (m_shapes.size() == m_keys.size()) {
            auto&& shape = m_shapes[hint];
            auto&& nextShape = m_shapes[hint + 1];

            switch (shape.interpolation) {
                case AnimationInterpolation::Constant:
                    return key.data.rotation;
                case AnimationInterpolation::Cubic:
                case AnimationInterpolation::Auto: {
                    const SR_MATH_NS::Quaternion& from = key.data.rotation;
                    const SR_MATH_NS::Quaternion& to = pNext->data.rotation;
                    const float_t sign = from.Dot(to) < 0.f ? -1.f : 1.f;

                    const float_t fromValues[4] = { from.x, from.y, from.z, from.w };
                    const float_t toValues[4] = { to.x * sign, to.y * sign, to.z * sign, to.w * sign };

                    float_t result[4];
                    for (uint8_t axis = 0; axis < 4; ++axis) {
                        result[axis] = AnimationCurveUtils::Hermite(fromValues[axis], shape.outTangent[axis], toValues[axis], nextShape.inTangent[axis] * sign, progress, duration);
                    }

                    return SR_MATH_NS::Quaternion(result[0], result[1], result[2], result[3]).NormalizeSafe();
                }
                default:
                    break;
            }
        }

        return key.data.rotation.Nlerp(pNext->data.rotation, progress);
    }

    void AnimationChannel::Sample(float_t time, uint32_t& hint, AnimationPose& pose, uint16_t poseBoneIndex) const {
        if (m_keys.empty() || poseBoneIndex >= pose.GetBonesCount()) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        switch (m_type) {
            case AnimationChannelType::Translation:
                pose.GetTranslations()[poseBoneIndex] = SampleVector(time, hint);
                break;
            case AnimationChannelType::Rotation:
                pose.GetRotations()[poseBoneIndex] = SampleRotation(time, hint);
                break;
            case AnimationChannelType::Scaling:
                pose.GetScales()[poseBoneIndex] = SampleVector(time, hint);
                break;
            default:
                SRHaltOnce("AnimationChannel::Sample() : unknown channel type!");
                break;
        }
    }

    AnimationChannel::LoadSlot AnimationChannel::PrepareLoad(const aiNodeAnim* pChannel, const Excluded& excluded, const SR_UTILS_NS::StringView prefixFrom, const SR_UTILS_NS::StringView prefixTo, uint32_t& channelsCount, uint32_t& keysCount) {
        LoadSlot slot;
        slot.pChannel = pChannel;

    #ifdef SR_UTILS_ASSIMP
        const SR_UTILS_NS::StringView channelName(pChannel->mNodeName.C_Str(), pChannel->mNodeName.length);
        if (!prefixFrom.empty() && channelName.starts_with(prefixFrom)) {
            SR_UTILS_NS::String renamed(prefixTo);
            renamed += channelName.substr(prefixFrom.size());
            slot.name = SR_UTILS_NS::StringAtom(renamed);
        }
        else {
            slot.name = SR_UTILS_NS::StringAtom(channelName);
        }

        const ExcludeBoneTransforms* pExcludeInfo = nullptr;
        if (auto&& pIt = excluded.find(slot.name); pIt != excluded.end()) {
            pExcludeInfo = &pIt->second;
        }

        slot.translation = pChannel->mNumPositionKeys > 0 && (!pExcludeInfo || !pExcludeInfo->translation);
        slot.rotation = pChannel->mNumRotationKeys > 0 && (!pExcludeInfo || !pExcludeInfo->rotation);
        slot.scale = pChannel->mNumScalingKeys > 0 && (!pExcludeInfo || !pExcludeInfo->scale);

        slot.firstChannel = channelsCount;
        slot.firstKey = keysCount;

        channelsCount += static_cast<uint32_t>(slot.translation) + static_cast<uint32_t>(slot.rotation) + static_cast<uint32_t>(slot.scale);
        keysCount += (slot.translation ? pChannel->mNumPositionKeys : 0) + (slot.rotation ? pChannel->mNumRotationKeys : 0) + (slot.scale ? pChannel->mNumScalingKeys : 0);
    #endif

        return slot;
    }

    void AnimationChannel::Load(const LoadSlot& slot, const LoadContext& context) {
        SR_TRACY_ZONE;

    #ifdef SR_UTILS_ASSIMP
        const aiNodeAnim* pChannel = slot.pChannel;

        SR_UTILS_NS::Optional<uint32_t> boneIndex;
        if (context.pSkeleton) {
            auto&& boneInfo = context.pSkeleton->GetBoneInfo(context.meshId, slot.name);
            if (boneInfo.boneId.has_value()) {
                boneIndex = boneInfo.boneId.value();
            }
        }

        uint32_t channelIndex = slot.firstChannel;
        uint32_t keyOffset = slot.firstKey;

        auto&& prepareChannel = [&](AnimationChannelType type, uint32_t keysCount) -> std::span<UnionAnimationKey> {
            auto&& channel = context.channels[channelIndex++];
            auto&& keys = context.pool.GetKeys(keyOffset, keysCount);
            keyOffset += keysCount;

            channel.SetKeys(keys);
            channel.SetName(slot.name);
            channel.SetType(type);
            if (boneIndex.has_value()) {
                channel.SetBoneIndex(static_cast<uint16_t>(boneIndex.value()));
            }

            return keys;
        };

        if (slot.translation) {
            auto&& keys = prepareChannel(AnimationChannelType::Translation, pChannel->mNumPositionKeys);
            for (uint32_t i = 0; i < pChannel->mNumPositionKeys; ++i) {
                auto&& key = pChannel->mPositionKeys[i];
                keys[i].data.translation = SR_MATH_NS::FVector3(key.mValue.x, key.mValue.y, key.mValue.z) * context.translationScale;
                keys[i].time = static_cast<float_t>(key.mTime) * context.invTicksPerSecond;
            }
        }

        if (slot.rotation) {
            auto&& keys = prepareChannel(AnimationChannelType::Rotation, pChannel->mNumRotationKeys);
            for (uint32_t i = 0; i < pChannel->mNumRotationKeys; ++i) {
                auto&& key = pChannel->mRotationKeys[i];
                keys[i].data.rotation = SR_MATH_NS::Quaternion(key.mValue.x, key.mValue.y, key.mValue.z, key.mValue.w);
                keys[i].time = static_cast<float_t>(key.mTime) * context.invTicksPerSecond;
            }
        }

        if (slot.scale) {
            auto&& keys = prepareChannel(AnimationChannelType::Scaling, pChannel->mNumScalingKeys);
            for (uint32_t i = 0; i < pChannel->mNumScalingKeys; ++i) {
                auto&& key = pChannel->mScalingKeys[i];
                keys[i].data.scaling = SR_MATH_NS::FVector3(key.mValue.x, key.mValue.y, key.mValue.z);
                keys[i].time = static_cast<float_t>(key.mTime) * context.invTicksPerSecond;
            }
        }
    #endif
    }

    void AnimationChannel::SetName(SR_UTILS_NS::StringAtom name) {
        m_name = name;
    }
}
