//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_POSE_NODE_H
#define SR_ENGINE_GRAPHICS_ANIMATION_POSE_NODE_H

#include <Graphics/Animations/AnimationContext.h>
#include <Graphics/Animations/AnimationClipEvents.h>

#include <Utils/Flux/Graph/FluxNativeNode.h>
#include <Utils/Types/RawPointerHolder.h>

namespace SR_ANIMATIONS_NS {
    class AnimationGraphInstance;
    class AnimationProgramRuntime;
    class AnimationPose;
    struct AnimationProgramNode;

    /// Состояние узла в экземпляре графа
    class SR_GRAPHICS_DLL_API AnimationNodeRuntime : public SR_UTILS_NS::NonCopyable {
    public:
        using Ptr = SR_UTILS_NS::RawPointerHolder<AnimationNodeRuntime>;

    public:
        ~AnimationNodeRuntime() override = default;

    public:
        /// Возвращает состояние к только что созданному без пересоздания, загруженные данные сохраняются
        virtual void Reset() { }

    };

    /// Вызов узла в экземпляре графа: входы узла, их значения и состояние узла
    struct SR_GRAPHICS_DLL_API AnimationNodeContext {
        AnimationNodeContext(UpdateContext& update, AnimationProgramRuntime& program, AnimationGraphInstance* pInstance, const AnimationProgramNode& node, AnimationNodeRuntime* pRuntime)
            : update(update)
            , program(program)
            , pInstance(pInstance)
            , node(node)
            , pRuntime(pRuntime)
        { }

        SR_NODISCARD bool HasPoseInput(uint32_t pin) const;
        /// Запрашивает обновление входа: вход обновится после всех своих потребителей с наибольшим из их весов
        void UpdateInput(uint32_t pin, float_t weight) const;
        /// Поза входа в pose; false - вход не подключен или позы не дал, pose тогда не меняется
        SR_NODISCARD bool EvaluateInput(uint32_t pin, AnimationPose& pose) const;

        /// Значение подключенного входа, fallback - если пин не подключен
        SR_NODISCARD float_t GetFloat(uint32_t pin, float_t fallback) const;
        SR_NODISCARD int32_t GetInt(uint32_t pin, int32_t fallback) const;
        SR_NODISCARD bool GetBool(uint32_t pin, bool fallback) const;

        /// Группа синхронизации нормализованного времени: в фазе обновления узел предлагает своё время с весом,
        /// в фазе позы берёт время лидера группы (true), если лидер другой узел. Пустая группа - без синхронизации
        void ProposeSyncLeader(SR_UTILS_NS::StringAtom group, float_t weight, float_t phase) const;
        SR_NODISCARD bool GetSyncLeaderPhase(SR_UTILS_NS::StringAtom group, float_t& phase) const;
        /// То же с продвижением лидера за кадр и позициями по меткам синхронизации клипа
        void ProposeSyncLeader(SR_UTILS_NS::StringAtom group, float_t weight, const AnimationSyncRange& range) const;
        SR_NODISCARD bool GetSyncLeader(SR_UTILS_NS::StringAtom group, AnimationSyncRange& range) const;
        /// Узел - лидер группы в этом кадре
        SR_NODISCARD bool IsSyncLeader(SR_UTILS_NS::StringAtom group) const;

        template<typename T> SR_NODISCARD T& GetRuntime() const { return *static_cast<T*>(pRuntime); }

        UpdateContext& update;
        /// программа графа, которому принадлежит узел: корневого или вложенного
        AnimationProgramRuntime& program;
        /// nullptr - граф исполняется без экземпляра, группы синхронизации не работают
        AnimationGraphInstance* pInstance = nullptr;
        const AnimationProgramNode& node;
        AnimationNodeRuntime* pRuntime = nullptr;
    };

    /// Узел графа позы. Исполняется анимационным бэкендом в две фазы за кадр: Update - время, логика
    /// и веса входов, Evaluate - запись позы. Входы с нулевым весом обновляются, но не вычисляются.
    /// @abstract
    class SR_GRAPHICS_DLL_API AnimationPoseNode : public SR_FLUX_NS::FluxNativeNode {
        SR_CLASS()
        using Super = SR_FLUX_NS::FluxNativeNode;
    public:
        SR_NODISCARD bool SupportsDomain(SR_FLUX_NS::FluxGraphDomain domain) const override;

        SR_NODISCARD virtual AnimationNodeRuntime::Ptr CreateRuntime() const;
        /// Запускает подготовку данных под скелет экземпляра (фоновый ретаргет) до первого проигрывания
        virtual void Prepare(const UpdateContext& context) const { }
        /// Один раз за кадр с наибольшим весом среди потребителей, после всех потребителей. По умолчанию обновляет все входы позы с тем же весом
        virtual void Update(const AnimationNodeContext& context, float_t weight) const;
        /// pose содержит reference pose; false - узел позы не дал
        SR_NODISCARD virtual bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const { return false; }

    protected:
        SR_NODISCARD static SR_FLUX_NS::FluxNativePin MakePosePin(SR_UTILS_NS::StringAtom name);
        SR_NODISCARD static SR_FLUX_NS::FluxNativePin MakeFloatPin(SR_UTILS_NS::StringAtom name);
        SR_NODISCARD static SR_FLUX_NS::FluxNativePin MakeBoolPin(SR_UTILS_NS::StringAtom name);
        SR_NODISCARD static SR_FLUX_NS::FluxNativePin MakeIntPin(SR_UTILS_NS::StringAtom name);
        /// Смешивает в pose входы firstPin..firstPin + count - 1 с весами pWeights; веса нормализуются
        SR_NODISCARD static bool EvaluateWeighted(const AnimationNodeContext& context, AnimationPose& pose, uint32_t firstPin, const float_t* pWeights, uint32_t count);

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_POSE_NODE_H
