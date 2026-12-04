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

    void AnimationChannel::Sample(float_t time, uint32_t& hint, AnimationPose& pose, uint16_t poseBoneIndex) const {
        const auto count = static_cast<uint32_t>(m_keys.size());
        if (count == 0 || poseBoneIndex >= pose.GetBonesCount()) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        const uint32_t index = FindKey(time, hint);
        hint = index;

        const UnionAnimationKey& key = m_keys[index];
        const UnionAnimationKey* pNextKey = nullptr;
        float_t progress = 0.f;

        if (index + 1 < count && time > key.time) {
            pNextKey = &m_keys[index + 1];
            const float_t interval = pNextKey->time - key.time;
            if (interval > 0.f) {
                progress = SR_CLAMP01((time - key.time) / interval);
            }
        }

        switch (m_type) {
            case AnimationChannelType::Translation:
                pose.GetTranslations()[poseBoneIndex] = pNextKey ? key.data.translation.Lerp(pNextKey->data.translation, progress) : key.data.translation;
                break;
            case AnimationChannelType::Rotation:
                pose.GetRotations()[poseBoneIndex] = pNextKey ? key.data.rotation.Nlerp(pNextKey->data.rotation, progress) : key.data.rotation;
                break;
            case AnimationChannelType::Scaling:
                pose.GetScales()[poseBoneIndex] = pNextKey ? key.data.scaling.Lerp(pNextKey->data.scaling, progress) : key.data.scaling;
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
