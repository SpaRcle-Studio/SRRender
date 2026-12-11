//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationPoseNodes.h>
#include <Graphics/Animations/AnimationClipPlayback.h>
#include <Graphics/Animations/AnimationClip.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Codegen/AnimationPoseNodes.generated.hpp>

namespace SR_ANIMATIONS_NS {
    void AnimationOutputNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakePosePin("Pose"));
    }

    bool AnimationOutputNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        return context.EvaluateInput(0, pose);
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationTransitionResultNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakeBoolPin("Can Enter"));
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationReferencePoseNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        outputs.emplace_back(MakePosePin("Pose"));
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationClipPlayerNode::AnimationClipPlayerNode()
        : Super()
        , m_clip(AnimationClip::GetClassStaticName(), AnimationClipData::GetClassStaticName())
    { }

    void AnimationClipPlayerNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakeFloatPin("Play Rate"));
        outputs.emplace_back(MakePosePin("Pose"));
    }

    AnimationNodeRuntime::Ptr AnimationClipPlayerNode::CreateRuntime() const {
        auto&& pRuntime = new AnimationClipPlayerRuntime();
        pRuntime->playback.cycleOffset = m_startPosition;
        pRuntime->playback.Reset();
        return AnimationNodeRuntime::Ptr(pRuntime);
    }

    void AnimationClipPlayerNode::Prepare(const UpdateContext& context) const {
        AnimationClipPlayback::Prepare(context, m_clip);
    }

    float_t AnimationClipPlayerNode::GetSpeed(const AnimationNodeContext& context) const {
        return m_speed * context.GetFloat(0, 1.f);
    }

    void AnimationClipPlayerNode::Update(const AnimationNodeContext& context, float_t weight) const {
        auto&& runtime = context.GetRuntime<AnimationClipPlayerRuntime>();
        runtime.weight = weight;

        AnimationPose* const pPose = context.update.pPose;
        const float_t parentWeight = context.update.weight;

        context.update.pPose = nullptr;
        /// в группе синхронизации события даёт лидер, он известен только после обновления всех узлов
        context.update.weight = m_syncGroup.empty() ? weight : 0.f;
        AnimationClipPlayback::Update(context.update, runtime.playback, m_clip, GetSpeed(context), m_loopMode);
        context.update.pPose = pPose;
        context.update.weight = parentWeight;

        auto&& playback = runtime.playback;
        if (playback.compiled && playback.duration > 0.f) {
            /// доигравший клип без цикла стоит на фазе 1, а не 0: иначе ведомые прыгают в начало
            const float_t fromPhase = playback.advanceFrom / playback.duration;
            const float_t toPhase = playback.sampleTime / playback.duration;

            AnimationSyncRange range;
            range.from = playback.syncTrack.GetPosition(playback.isLooping ? AnimationClipEventsUtils::WrapPhase(fromPhase) : SR_CLAMP01(fromPhase));
            range.to = playback.syncTrack.GetPosition(playback.isLooping ? AnimationClipEventsUtils::WrapPhase(toPhase) : SR_CLAMP01(toPhase));
            range.to.phase = playback.sampleTime / playback.duration;
            range.delta = playback.advanceDelta / playback.duration;
            context.ProposeSyncLeader(m_syncGroup, weight, range);
        }
    }

    bool AnimationClipPlayerNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        auto&& runtime = context.GetRuntime<AnimationClipPlayerRuntime>();

        auto&& playback = runtime.playback;
        AnimationSyncRange range;
        if (playback.compiled && playback.duration > 0.f && context.GetSyncLeader(m_syncGroup, range)) {
            float_t from = range.from.phase;
            float_t delta = range.delta;

            if (playback.syncTrack.FindPhase(range.from, playback.advanceFrom / playback.duration, from)) {
                float_t markerTo = 0.f;
                if (playback.syncTrack.FindPhase(range.to, from, markerTo)) {
                    delta = AnimationClipEventsUtils::PhaseDelta(from, markerTo, range.delta);
                }
            }

            const float_t to = from + delta;

            playback.advanceFrom = from * playback.duration;
            playback.advanceDelta = delta * playback.duration;
            playback.sampleTime = playback.isLooping ? AnimationClipEventsUtils::WrapPhase(to) * playback.duration : SR_CLAMP01(to) * playback.duration;
            playback.time = playback.sampleTime;
        }
        else if (playback.compiled && context.IsSyncLeader(m_syncGroup)) {
            if (auto&& pClip = m_clip.GetData<AnimationClipData>()) {
                AnimationClipPlayback::CollectEvents(context.update, playback, *pClip, runtime.weight);
            }
        }

        AnimationPose* const pPose = context.update.pPose;
        context.update.pPose = &pose;
        AnimationClipPlayback::Update(context.update, runtime.playback, m_clip, GetSpeed(context), m_loopMode);
        context.update.pPose = pPose;

        return runtime.playback.compiled;
    }

    void AnimationClipPlayerNode::SetClip(const SR_UTILS_NS::AssetSlot& source) {
        AnimationClipPlayback::AssignClip(m_clip, source);
        MarkGraphDirty();
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationBlendNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakePosePin("A"));
        inputs.emplace_back(MakePosePin("B"));
        inputs.emplace_back(MakeFloatPin("Alpha"));
        outputs.emplace_back(MakePosePin("Pose"));
    }

    float_t AnimationBlendNode::GetAlpha(const AnimationNodeContext& context) const {
        return SR_CLAMP(context.GetFloat(2, m_alpha), 0.f, 1.f);
    }

    void AnimationBlendNode::Update(const AnimationNodeContext& context, float_t weight) const {
        const float_t alpha = GetAlpha(context);
        context.UpdateInput(0, weight * (1.f - alpha));
        context.UpdateInput(1, weight * alpha);
    }

    bool AnimationBlendNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        SR_TRACY_ZONE;

        const float_t alpha = GetAlpha(context);

        if (SR_EQUALS(alpha, 0.f) || !context.HasPoseInput(1)) {
            return context.EvaluateInput(0, pose);
        }

        if (SR_EQUALS(alpha, 1.f) || !context.HasPoseInput(0)) {
            return context.EvaluateInput(1, pose);
        }

        const bool hasFirst = context.EvaluateInput(0, pose);

        auto&& pSecond = context.update.pPosePool->Acquire(pose.GetBonesCount());
        pSecond->CopyFrom(*context.update.pReferencePose);
        const bool hasSecond = context.EvaluateInput(1, *pSecond);

        if (hasSecond) {
            pose.BlendTo(*pSecond, alpha, m_blendMode);
        }

        context.update.pPosePool->Release(pSecond);

        return hasFirst || hasSecond;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationNodeRuntime::Ptr AnimationBlendListNode::CreateRuntime() const {
        return AnimationNodeRuntime::Ptr(new AnimationBlendListRuntime());
    }

    void AnimationBlendListNode::Update(const AnimationNodeContext& context, float_t weight) const {
        auto&& runtime = context.GetRuntime<AnimationBlendListRuntime>();

        const uint32_t count = GetPoseCount();
        if (runtime.weights.size() != count) {
            runtime.weights.resize(count);
            runtime.isInitialized = false;
        }

        if (count == 0) {
            return;
        }

        const uint32_t active = SR_MIN(GetActiveIndex(context), count - 1);

        if (!runtime.isInitialized || m_blendTime <= 0.f) {
            runtime.isInitialized = true;
            for (uint32_t i = 0; i < count; ++i) {
                runtime.weights[i] = i == active ? 1.f : 0.f;
            }
        }
        else {
            const float_t activeWeight = SR_MIN(runtime.weights[active] + context.update.dt / m_blendTime, 1.f);

            float_t othersWeight = 0.f;
            for (uint32_t i = 0; i < count; ++i) {
                if (i != active) {
                    othersWeight += runtime.weights[i];
                }
            }

            const float_t othersScale = othersWeight > SR_FLT_EPSILON ? (1.f - activeWeight) / othersWeight : 0.f;
            for (uint32_t i = 0; i < count; ++i) {
                runtime.weights[i] = i == active ? activeWeight : runtime.weights[i] * othersScale;
            }

            if (othersWeight <= SR_FLT_EPSILON) {
                runtime.weights[active] = 1.f;
            }
        }

        for (uint32_t i = 0; i < count; ++i) {
            context.UpdateInput(i + 1, weight * runtime.weights[i]);
        }
    }

    bool AnimationBlendListNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        auto&& runtime = context.GetRuntime<AnimationBlendListRuntime>();
        return EvaluateWeighted(context, pose, 1, runtime.weights.data(), static_cast<uint32_t>(runtime.weights.size()));
    }

    void AnimationBlendByBoolNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakeBoolPin("Active"));
        inputs.emplace_back(MakePosePin("True"));
        inputs.emplace_back(MakePosePin("False"));
        outputs.emplace_back(MakePosePin("Pose"));
    }

    uint32_t AnimationBlendByBoolNode::GetActiveIndex(const AnimationNodeContext& context) const {
        return context.GetBool(0, false) ? 0 : 1;
    }

    void AnimationBlendByIntNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakeIntPin("Active Index"));
        for (uint32_t i = 0; i < m_poseCount; ++i) {
            inputs.emplace_back(MakePosePin(SR_FORMAT("Pose {}", i)));
        }
        outputs.emplace_back(MakePosePin("Pose"));
    }

    uint32_t AnimationBlendByIntNode::GetActiveIndex(const AnimationNodeContext& context) const {
        return static_cast<uint32_t>(SR_MAX(context.GetInt(0, 0), 0));
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationStateMachineNode::AnimationStateMachineNode()
        : Super()
    {
        SetMachine(new AnimationStateMachine());
    }

    AnimationStateMachineNode::~AnimationStateMachineNode() {
        if (m_stateMachine) {
            m_stateMachine->SetNode(nullptr);
        }
    }

    void AnimationStateMachineNode::OnPostLoad() {
        Super::OnPostLoad();
        if (!m_stateMachine) {
            m_stateMachine = new AnimationStateMachine();
        }
        m_stateMachine->SetNode(this);
    }

    void AnimationStateMachineNode::CloneTo(SR_UTILS_NS::SRClass& clone) const {
        Super::CloneTo(clone);
        auto&& cloneNode = static_cast<AnimationStateMachineNode&>(clone);
        if (cloneNode.m_stateMachine) {
            cloneNode.m_stateMachine->SetNode(&cloneNode);
        }
    }

    void AnimationStateMachineNode::SetMachine(const AnimationStateMachine::Ptr& pMachine) {
        if (m_stateMachine) {
            m_stateMachine->SetNode(nullptr);
        }
        m_stateMachine = pMachine;
        if (m_stateMachine) {
            m_stateMachine->SetNode(this);
        }
        MarkGraphDirty();
    }

    SR_UTILS_NS::StringAtom AnimationStateMachineNode::GetTitle() const {
        static const SR_UTILS_NS::StringAtom title = "State Machine";
        return m_name.empty() ? title : m_name;
    }

    void AnimationStateMachineNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        outputs.emplace_back(MakePosePin("Pose"));
    }

    AnimationNodeRuntime::Ptr AnimationStateMachineNode::CreateRuntime() const {
        auto&& pRuntime = new AnimationStateMachineNodeRuntime();
        if (m_stateMachine) {
            pRuntime->machine = m_stateMachine->CreateRuntime(true);
        }
        return AnimationNodeRuntime::Ptr(pRuntime);
    }

    void AnimationStateMachineNode::Prepare(const UpdateContext& context) const {
        if (m_stateMachine) {
            m_stateMachine->Prepare(context);
        }
    }

    void AnimationStateMachineNode::Update(const AnimationNodeContext& context, float_t weight) const {
        auto&& runtime = context.GetRuntime<AnimationStateMachineNodeRuntime>();
        runtime.weight = weight;

        if (!m_stateMachine || !runtime.machine) {
            return;
        }

        const float_t parentWeight = context.update.weight;
        context.update.weight = weight;
        m_stateMachine->Update(context.update, *runtime.machine);
        context.update.weight = parentWeight;
    }

    bool AnimationStateMachineNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        auto&& runtime = context.GetRuntime<AnimationStateMachineNodeRuntime>();
        if (!m_stateMachine || !runtime.machine) {
            return false;
        }

        AnimationPose* const pPose = context.update.pPose;
        const float_t parentWeight = context.update.weight;

        context.update.pPose = &pose;
        context.update.weight = runtime.weight;
        const bool hasPose = m_stateMachine->Evaluate(context.update, *runtime.machine);
        context.update.pPose = pPose;
        context.update.weight = parentWeight;

        return hasPose;
    }

    void AnimationStateMachineNodeRuntime::Reset() {
        if (machine) {
            machine->Restart();
        }
        weight = 1.f;
    }
}
