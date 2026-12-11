//
// Created by Monika on 03.07.2024.
//

#ifndef SR_ENGINE_ANIMATION_CONTEXT_H
#define SR_ENGINE_ANIMATION_CONTEXT_H

#include <Graphics/Animations/AnimationCommon.h>

namespace SR_ANIMATIONS_NS {
    class AnimationPose;
    class AnimationPosePool;
    class AnimationGraph;
    class AnimationGraphInstance;
    class AnimationBoneHierarchy;
    class Skeleton;
    class SkeletonRig;
    class AnimationPropertyBindings;
    struct AnimationStateEvent;
    struct AnimationEvent;

    struct SR_GRAPHICS_DLL_API UpdateContext : public SR_UTILS_NS::SRClass {
        SR_STRUCT()

        float_t dt = 0.f;
        /// Номер обновления аниматора: стейт, вызванный повторно в том же обновлении, не продвигает время
        uint64_t frame = 0;
        float_t tolerance = 0.f;
        /// Итоговый вес ветки, которая сейчас обновляется (стейт, машина); по нему узлы предлагают лидера группы синхронизации
        float_t weight = 1.f;

        /// Поза, в которую нода или стейт записывает результат. Перед записью она содержит reference pose
        AnimationPose* pPose = nullptr;
        AnimationPosePool* pPosePool = nullptr;
        const AnimationPose* pReferencePose = nullptr;
        /// Маска AnimationPoseComponent по костям: какие компоненты записываются в трансформы
        SR_UTILS_NS::Vector<uint8_t>* pAnimatedBones = nullptr;
        /// Иерархия костей позы для масок костей; nullptr - маски не применяются
        const AnimationBoneHierarchy* pBoneHierarchy = nullptr;

        AnimationGraph* pGraph = nullptr;
        AnimationGraphInstance* pInstance = nullptr;
        /// значения параметров экземпляра графа; переходы гасят в них триггеры
        AnimationParameterValues* pParameters = nullptr;
        /// события входа и выхода стейтов за обновление, nullptr - не собираются
        SR_UTILS_NS::Vector<AnimationStateEvent>* pStateEvents = nullptr;
        /// события клипов за обновление, nullptr - не собираются
        SR_UTILS_NS::Vector<AnimationEvent>* pEvents = nullptr;
        /// анимируемые свойства экземпляра: клип регистрирует в них свои кривые; nullptr - кривые свойств не проигрываются
        AnimationPropertyBindings* pProperties = nullptr;
        const SkeletonRig* pRig = nullptr;
        Skeleton* pSkeleton = nullptr;
    };
}

#endif //SR_ENGINE_ANIMATION_CONTEXT_H
