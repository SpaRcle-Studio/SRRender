//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationBoneMask.h>

#include <Codegen/AnimationBoneMask.generated.hpp>

namespace SR_ANIMATIONS_NS {
    void AnimationBoneHierarchy::Clear() {
        static std::atomic<uint64_t> nextId = 1;

        m_names.clear();
        m_parents.clear();
        m_id = nextId.fetch_add(1);
    }

    void AnimationBoneHierarchy::AddBone(const SR_UTILS_NS::StringAtom name, const uint16_t parent) {
        m_names.emplace_back(name);
        m_parents.emplace_back(parent);
    }

    uint16_t AnimationBoneHierarchy::Find(const SR_UTILS_NS::StringAtom name) const {
        for (uint16_t i = 0; i < m_names.size(); ++i) {
            if (m_names[i] == name) {
                return i;
            }
        }
        return SR_UINT16_MAX;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationBoneMask::Build(const AnimationBoneHierarchy& hierarchy, SR_UTILS_NS::Vector<float_t>& weights) const {
        const uint16_t count = hierarchy.GetBonesCount();
        weights.resize(count);

        SR_UTILS_NS::Vector<uint16_t> branchBones;
        branchBones.reserve(branches.size());
        for (auto&& branch : branches) {
            branchBones.emplace_back(hierarchy.Find(branch.bone));
        }

        for (uint16_t bone = 0; bone < count; ++bone) {
            float_t weight = 0.f;
            bool isExcluded = false;

            for (uint32_t i = 0; i < branches.size(); ++i) {
                if (branchBones[i] == SR_UINT16_MAX) {
                    continue;
                }

                int32_t depth = 0;
                uint16_t current = bone;
                while (current != SR_UINT16_MAX && current != branchBones[i]) {
                    current = hierarchy.GetParent(current);
                    ++depth;
                }

                if (current == SR_UINT16_MAX) {
                    continue;
                }

                const int32_t blendDepth = branches[i].blendDepth;
                if (blendDepth < 0) {
                    isExcluded = true;
                    break;
                }

                const float_t branchWeight = blendDepth == 0 ? 1.f : SR_MIN(static_cast<float_t>(depth + 1) / static_cast<float_t>(blendDepth), 1.f);
                weight = SR_MAX(weight, branchWeight);
            }

            weights[bone] = isExcluded ? 0.f : weight;
        }
    }

    /// ----------------------------------------------------------------------------------------------------------------

    const SR_UTILS_NS::Vector<float_t>* AnimationBoneMaskCache::Get(const AnimationBoneMask& mask, const AnimationBoneHierarchy* pHierarchy) {
        if (mask.IsEmpty() || !pHierarchy) {
            return nullptr;
        }

        if (hierarchyId != pHierarchy->GetId()) {
            hierarchyId = pHierarchy->GetId();
            mask.Build(*pHierarchy, weights);
        }

        return &weights;
    }
}
