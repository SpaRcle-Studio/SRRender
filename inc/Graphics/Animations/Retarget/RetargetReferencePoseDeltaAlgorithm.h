//
// Created by Monika on 01.07.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATIONS_RETARGET_REFERENCE_POSE_DELTA_ALGORITHM_H
#define SR_ENGINE_GRAPHICS_ANIMATIONS_RETARGET_REFERENCE_POSE_DELTA_ALGORITHM_H

#include <Graphics/Animations/Retarget/RetargetProfile.h>

namespace SR_HTYPES_NS {
    struct MeshSceneStructure;
}

namespace SR_ANIMATIONS_NS {
    struct RetargetReferencePoseDeltaAlgorithmState {
        struct RotationFollowState {
            bool initialized = false;
            bool hasLastLocal = false;
            SR_MATH_NS::Quaternion sourceToTargetOffset;
            SR_MATH_NS::Quaternion lastLocal;
        };
        using RotationFollowStateMap = SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, RotationFollowState>;

        /// Соответствие узлов скелетов и их reference-повороты: зависит только от rig, их скелетов и положения скелетов в мире, не от кадра
        struct RetargetFrameMapping {
            /// в пространстве скелета без локального трансформа корневого узла: его заменяет трансформ GameObject скелета
            SR_UTILS_NS::Vector<SR_MATH_NS::Quaternion> sourceReferenceRotations;
            SR_UTILS_NS::Vector<SR_MATH_NS::Quaternion> targetReferenceRotations;
            /// мировой поворот, совмещающий направления кости цели в rest с направлениями соответствующей кости источника в rest
            SR_UTILS_NS::Vector<SR_MATH_NS::Quaternion> targetAlignments;
            /// максимальный угол между направлениями кости цели после выравнивания и направлениями источника в rest, в градусах
            SR_UTILS_NS::Vector<float_t> targetAlignmentErrors;
            /// индекс узла источника для каждого узла цели, SR_UINT16_MAX - узел не ретаргетится
            SR_UTILS_NS::Vector<uint16_t> targetToSourceNode;
            /// соседний по цепочке узел источника, к повороту которого интерполируется поворот узла из targetToSourceNode,
            /// когда в цепочках разное число костей; SR_UINT16_MAX - без интерполяции
            SR_UTILS_NS::Vector<uint16_t> targetToSourceBlendNode;
            SR_UTILS_NS::Vector<float_t> targetToSourceBlendWeights;
            const SR_HTYPES_NS::MeshSceneStructure* pSourceScene = nullptr;
            const SR_HTYPES_NS::MeshSceneStructure* pTargetScene = nullptr;
            /// узел цели, которому переносится трансляция (корень бёдер)
            uint16_t translationNode = SR_UINT16_MAX;
            /// мировые позиции бёдер в rest: переносится смещение от rest, а не абсолютная позиция
            SR_MATH_NS::FVector3 sourceRestTranslation;
            SR_MATH_NS::FVector3 targetRestTranslation;
            /// отношение длины ног цели к длине ног источника
            float_t translationScale = 1.f;
        };

        struct RetargetFrameContext {
            explicit RetargetFrameContext(RotationFollowStateMap& rotationFollowStates)
                : rotationFollowStates(rotationFollowStates)
            { }
            SR_ANIMATIONS_NS::Skeleton::Ptr pSourceSkeleton;
            SR_ANIMATIONS_NS::Skeleton::Ptr pTargetSkeleton;
            RotationFollowStateMap& rotationFollowStates;
            SR_MATH_NS::FVector3 targetHipsOffset;
            SR_MATH_NS::FVector3 scaleFactor = SR_MATH_NS::FVector3::One();
            /// nullptr - соответствие строится на каждый вызов RetargetFrame
            const RetargetFrameMapping* pMapping = nullptr;
        };

        SR_UTILS_NS::Vector<uint16_t> channelBones;
        SR_UTILS_NS::Vector<uint32_t> channelHints;
        SR_UTILS_NS::Vector<uint8_t> animatedBones;
        AnimationPose pose;
        RotationFollowStateMap rotationFollowStates;
        RetargetFrameMapping mapping;
        /// первый из трёх каналов (трансляция, поворот, масштаб) кости в targetChannels
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, uint32_t> boneChannels;
        float_t animationTime = 0.f;
        bool initialized = false;
    };


    class SR_GRAPHICS_DLL_API RetargetReferencePoseDeltaAlgorithm final : public RetargetAlgorithmBase {
        SR_CLASS()
        using Super = RetargetAlgorithmBase;
    public:
        bool Retarget(RetargetAnimationContext& context) const override;

        static void RetargetFrame(RetargetReferencePoseDeltaAlgorithmState::RetargetFrameContext& context, uint32_t frame);
        /// false - у скелетов нет rig или данных скелета: mapping пустой, RetargetFrame ничего не меняет.
        /// pSourceContext - rest скелета клипа, заменяющий rest скелета rig источника
        static bool BuildFrameMapping(
            const Skeleton& sourceSkeleton,
            const Skeleton& targetSkeleton,
            RetargetReferencePoseDeltaAlgorithmState::RetargetFrameMapping& mapping,
            const RetargetAnimationContext* pSourceContext = nullptr
        );

        /// Поворот, переводящий направления from в направления to по наименьшим квадратам; для одного направления - кратчайший
        SR_NODISCARD static SR_MATH_NS::Quaternion FitAlignment(const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& from, const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& to);

    private:
        static void ApplyFrame(RetargetReferencePoseDeltaAlgorithmState::RetargetFrameContext& context, const RetargetReferencePoseDeltaAlgorithmState::RetargetFrameMapping& mapping);

        /// Для каждой сопоставленной кости цели направления на ближайших сопоставленных потомков совмещаются в rest с направлениями источника.
        /// Кость без таких потомков наследует выравнивание ближайшего сопоставленного предка
        static void BuildAlignments(
            const SR_HTYPES_NS::MeshSceneStructure& sourceScene,
            const SR_HTYPES_NS::MeshSceneStructure& targetScene,
            const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& sourceRestPositions,
            const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& targetRestPositions,
            RetargetReferencePoseDeltaAlgorithmState::RetargetFrameMapping& mapping
        );

        void PrepareState(const RetargetAnimationContext& context) const;
        void AnimateSourceObject(const RetargetAnimationContext& context, float_t animationTime) const;
        void ApplyAnimation(const RetargetAnimationContext& context) const;
        void SaveFrameToAnimation(RetargetAnimationContext& context, uint32_t frame, uint32_t framesCount, float_t time) const;
        void ClearState() const;

    private:
        SR_NODISCARD static RetargetReferencePoseDeltaAlgorithmState& GetState();

    private:
        /// @property @group(Animation)
        float_t m_bakeFPS = 60.f;
        /// @property @group(Animation) @drag(0.01f)
        float_t m_animationTolerance = 1.0f;

        /// @property @group(Quality) @tooltip(Предупреждать, если направления кости в rest после выравнивания расходятся с источником больше этого угла: обычно ошибка сопоставления костей)
        float_t m_alignmentWarningAngle = 45.f;
        /// @property @group(Quality) @tooltip(Предупреждать, если IK-коррекция меняет локальный поворот кости больше этого угла)
        float_t m_correctionWarningAngle = 30.f;

        /// @property @group(Offsets)
        float_t m_scaleFactor = 1.f;
        /// @property @group(Offsets)
        SR_MATH_NS::FVector3 m_targetHipsOffset = SR_MATH_NS::FVector3::Zero();

    };
}

#endif // SR_ENGINE_GRAPHICS_ANIMATIONS_RETARGET_REFERENCE_POSE_DELTA_ALGORITHM_H

