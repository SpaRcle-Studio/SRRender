//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_BONE_MASK_H
#define SR_ENGINE_GRAPHICS_ANIMATION_BONE_MASK_H

#include <Graphics/Animations/AnimationContext.h>

namespace SR_ANIMATIONS_NS {
    /// Имена и родители костей в порядке AnimationPose: родитель всегда раньше потомков
    class SR_GRAPHICS_DLL_API AnimationBoneHierarchy final : public SR_UTILS_NS::NonCopyable {
    public:
        /// Новый id: маски, построенные по прежнему составу костей, перестраиваются
        void Clear();
        void AddBone(SR_UTILS_NS::StringAtom name, uint16_t parent);

        SR_NODISCARD uint16_t Find(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD uint16_t GetBonesCount() const noexcept { return static_cast<uint16_t>(m_names.size()); }
        SR_NODISCARD uint16_t GetParent(uint16_t bone) const noexcept { return m_parents[bone]; }
        SR_NODISCARD SR_UTILS_NS::StringAtom GetName(uint16_t bone) const noexcept { return m_names[bone]; }
        SR_NODISCARD uint64_t GetId() const noexcept { return m_id; }

    private:
        SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> m_names;
        SR_UTILS_NS::Vector<uint16_t> m_parents;
        uint64_t m_id = 0;

    };

    struct SR_GRAPHICS_DLL_API AnimationBoneMaskBranch : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    public:
        /// @property @tooltip(Имя кости скелета или гуманоидной кости rig (Hips, Spine, Chest, Neck, LeftUpperArm...))
        SR_UTILS_NS::StringAtom bone;
        /// @property @tooltip(0 - кость и все потомки целиком; N - вес нарастает на N костей вглубь; меньше 0 - ветка исключается)
        int32_t blendDepth = 0;

    };

    /// Веса костей по веткам: ветка задаёт кость и всех её потомков. Пустая маска - все кости с весом 1
    struct SR_GRAPHICS_DLL_API AnimationBoneMask : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    public:
        SR_NODISCARD bool IsEmpty() const noexcept { return branches.empty(); }
        /// Кость ветки, которой нет в иерархии, ищется как гуманоидная кость pRig
        void Build(const AnimationBoneHierarchy& hierarchy, const SkeletonRig* pRig, SR_UTILS_NS::Vector<float_t>& weights) const;

    public:
        /// @property
        SR_UTILS_NS::Vector<AnimationBoneMaskBranch> branches;

    };

    /// Веса маски, построенные под иерархию экземпляра; перестраиваются при смене её состава
    struct SR_GRAPHICS_DLL_API AnimationBoneMaskCache {
        /// nullptr - маска пустая или иерархии нет: все кости с весом 1
        SR_NODISCARD const SR_UTILS_NS::Vector<float_t>* Get(const AnimationBoneMask& mask, const UpdateContext& context);

        SR_UTILS_NS::Vector<float_t> weights;
        uint64_t hierarchyId = SR_UINT64_MAX;
        const SkeletonRig* pRig = nullptr;
    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_BONE_MASK_H
