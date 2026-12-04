//
// Created by Monika on 01.07.2026.
//

#include <Graphics/Animations/Retarget/RetargetReferencePoseDeltaAlgorithm.h>

#include <Graphics/Animations/AnimationChannel.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Utils/Animations/HumanoidBoneType.h>

#include <Utils/Common/EnumReflector.h>
#include <Utils/Types/RawMesh.h>

#include <Codegen/RetargetReferencePoseDeltaAlgorithm.generated.hpp>

namespace SR_ANIMATIONS_NS {
    bool RetargetReferencePoseDeltaAlgorithm::Retarget(RetargetAnimationContext& context) const {
        SR_TRACY_ZONE;

        if (!context.pSourceSkeleton || !context.pTargetSkeleton) {
            SR_ERROR("RetargetReferencePoseDeltaAlgorithm::Retarget() : source or target skeleton is null!");
            return false;
        }

        if (m_bakeFPS <= 0.f) {
            SR_ERROR("RetargetReferencePoseDeltaAlgorithm::Retarget() : bake FPS must be positive!");
            return false;
        }

        float_t duration = 0.f;
        for (auto&& channel : context.sourceChannels) {
            if (!channel.GetKeys().empty()) {
                duration = SR_MAX(duration, channel.GetKeys().back().time);
            }
        }
        const uint32_t bakedFramesCount = static_cast<uint32_t>(std::ceil(duration * m_bakeFPS)) + 1;

        context.targetKeyFramesPerChannel = 0;
        context.pTargetSkeleton->ForEachTransform([&](auto&& transform) {
            auto&& pGameObject = transform.GetGameObject();
            if (!pGameObject) {
                return;
            }

            const SR_UTILS_NS::StringAtom boneName = pGameObject->GetName();
            if (!boneName.empty()) {
                context.targetKeyFramesPerChannel++;
            }
        });

        context.pKeysPool = new KeysPool(context.targetKeyFramesPerChannel * bakedFramesCount * 3);

        PrepareState(context);

        if (context.pProfile && context.pProfile->IKCorrection) {
            context.pProfile->IKCorrection->ResetState();
        }

        auto&& state = GetState();
        BuildFrameMapping(*context.pSourceSkeleton, *context.pTargetSkeleton, state.mapping);

        RetargetReferencePoseDeltaAlgorithmState::RetargetFrameContext frameContext(state.rotationFollowStates);
        frameContext.pSourceSkeleton = context.pSourceSkeleton;
        frameContext.pTargetSkeleton = context.pTargetSkeleton;
        frameContext.targetHipsOffset = m_targetHipsOffset;
        frameContext.scaleFactor = m_scaleFactor;
        frameContext.pMapping = &state.mapping;

        for (uint32_t frame = 0; frame < bakedFramesCount; ++frame) {
            if (context.IsCancelled()) {
                ClearState();
                return false;
            }

            /// время последнего кадра за длительностью источника удлинило бы клип
            const float_t time = SR_MIN(static_cast<float_t>(frame) / m_bakeFPS, duration);

            AnimateSourceObject(context, time);
            ApplyAnimation(context);

            RetargetFrame(frameContext, frame);

            if (context.pProfile && context.pProfile->IKCorrection) {
                context.pProfile->IKCorrection->Apply(context);
            }

            SaveFrameToAnimation(context, frame, bakedFramesCount, time);
        }

        context.targetChannels.erase_if([](const AnimationChannel& channel) {
            return !channel.IsValid();
        });

        ClearState();

        return true;
    }

    void RetargetReferencePoseDeltaAlgorithm::SaveFrameToAnimation(RetargetAnimationContext& context, uint32_t frame, uint32_t framesCount, float_t time) const {
        SR_TRACY_ZONE;

        auto&& targetChannels = context.targetChannels;
        auto&& pTargetSkeleton = context.pTargetSkeleton;
        if (!pTargetSkeleton) {
            return;
        }

        auto&& boneChannels = GetState().boneChannels;

        auto&& targetSkeletonHolder = context.targetRig.GetSkeleton();
        auto&& pTargetRawMesh = targetSkeletonHolder.GetRawMesh();
        const uint32_t targetMeshId = targetSkeletonHolder.GetMeshId();

        auto createChannel = [&](SR_UTILS_NS::StringAtom boneName, AnimationChannelType type) {
            auto&& channel = targetChannels.emplace_back();
            channel.SetName(boneName);
            channel.SetKeys(context.pKeysPool->AllocateUnionKeys(framesCount));
            channel.SetType(type);

            if (pTargetRawMesh && targetMeshId != SR_ID_INVALID) {
                auto&& info = pTargetRawMesh->GetBoneInfo(targetMeshId, boneName);
                if (info.boneId.has_value()) {
                    channel.SetBoneIndex(static_cast<uint16_t>(info.boneId.value()));
                }
            }
        };

        pTargetSkeleton->ForEachTransform([&](auto&& transform) {
            auto&& pGameObject = transform.GetGameObject();
            if (!pGameObject) {
                return;
            }

            const SR_UTILS_NS::StringAtom boneName = pGameObject->GetName();
            if (boneName.empty()) {
                return;
            }

            uint32_t firstChannel = 0;
            if (auto&& pIt = boneChannels.find(boneName); pIt != boneChannels.end()) {
                firstChannel = pIt->second;
            }
            else {
                firstChannel = static_cast<uint32_t>(targetChannels.size());
                boneChannels.emplace(boneName, firstChannel);
                createChannel(boneName, AnimationChannelType::Translation);
                createChannel(boneName, AnimationChannelType::Rotation);
                createChannel(boneName, AnimationChannelType::Scaling);
            }

            auto&& tKey = targetChannels[firstChannel].GetKeys()[frame];
            tKey.time = time;
            tKey.data.translation = transform.GetTranslation();

            auto&& rKey = targetChannels[firstChannel + 1].GetKeys()[frame];
            rKey.time = time;
            rKey.data.rotation = transform.GetQuaternion().NormalizeSafe();

            auto&& sKey = targetChannels[firstChannel + 2].GetKeys()[frame];
            sKey.time = time;
            sKey.data.scaling = transform.GetScale();
        });
    }

    RetargetReferencePoseDeltaAlgorithmState& RetargetReferencePoseDeltaAlgorithm::GetState() {
        static RetargetReferencePoseDeltaAlgorithmState state;
        return state;
    }

    void RetargetReferencePoseDeltaAlgorithm::PrepareState(const RetargetAnimationContext& context) const {
        SR_TRACY_ZONE;

        auto&& state = GetState();
        auto&& pSkeleton = context.pSourceSkeleton;
        auto&& channels = context.sourceChannels;

        const uint16_t bonesCount = pSkeleton->GetAnimationBonesCount();
        state.pose.CopyFrom(pSkeleton->GetReferencePose());
        state.animatedBones.resize(bonesCount);
        memset(state.animatedBones.data(), AnimationPoseComponent::None, bonesCount * sizeof(uint8_t));

        state.channelBones.resize(channels.size());
        state.channelHints.resize(channels.size());

        for (uint32_t i = 0; i < channels.size(); ++i) {
            auto&& channel = channels[i];
            state.channelBones[i] = SR_UINT16_MAX;
            state.channelHints[i] = 0;

            if (!channel.HasBoneIndex() || channel.GetKeys().empty()) {
                continue;
            }

            const uint16_t boneIndex = pSkeleton->GetAnimationBoneIndex(channel.GetChannelName());
            if (boneIndex == SR_UINT16_MAX) {
                continue;
            }

            state.channelBones[i] = boneIndex;

            switch (channel.GetType()) {
                case AnimationChannelType::Translation: state.animatedBones[boneIndex] |= AnimationPoseComponent::Translation; break;
                case AnimationChannelType::Rotation: state.animatedBones[boneIndex] |= AnimationPoseComponent::Rotation; break;
                case AnimationChannelType::Scaling: state.animatedBones[boneIndex] |= AnimationPoseComponent::Scale; break;
                default: break;
            }
        }
    }

    void RetargetReferencePoseDeltaAlgorithm::AnimateSourceObject(const RetargetAnimationContext& context, float_t animationTime) const {
        SR_TRACY_ZONE;

        auto&& channels = context.sourceChannels;
        auto&& state = GetState();

        for (uint32_t i = 0; i < channels.size(); ++i) {
            const uint16_t boneIndex = state.channelBones[i];
            if (boneIndex == SR_UINT16_MAX) SR_UNLIKELY_ATTRIBUTE {
                continue;
            }
            channels[i].Sample(animationTime, state.channelHints[i], state.pose, boneIndex);
        }
    }

    void RetargetReferencePoseDeltaAlgorithm::RetargetFrame(RetargetReferencePoseDeltaAlgorithmState::RetargetFrameContext& context, SR_MAYBE_UNUSED uint32_t frame) {
        SR_TRACY_ZONE;

        if (context.pMapping) {
            ApplyFrame(context, *context.pMapping);
            return;
        }

        RetargetReferencePoseDeltaAlgorithmState::RetargetFrameMapping mapping;
        if (BuildFrameMapping(*context.pSourceSkeleton, *context.pTargetSkeleton, mapping)) {
            ApplyFrame(context, mapping);
        }
    }

    bool RetargetReferencePoseDeltaAlgorithm::BuildFrameMapping(const Skeleton& sourceSkeleton, const Skeleton& targetSkeleton, RetargetReferencePoseDeltaAlgorithmState::RetargetFrameMapping& mapping) {
        SR_TRACY_ZONE;

        mapping.targetToSourceNode.clear();
        mapping.pSourceScene = nullptr;
        mapping.pTargetScene = nullptr;
        mapping.translationNode = SR_UINT16_MAX;

        auto&& pSourceRig = sourceSkeleton.GetRig();
        auto&& pTargetRig = targetSkeleton.GetRig();
        if (!pSourceRig || !pTargetRig) {
            return false;
        }

        auto&& sourceRig = *pSourceRig;
        auto&& targetRig = *pTargetRig;

        auto&& pSourceRawMesh = sourceRig.GetSkeleton().GetRawMesh();
        auto&& pTargetRawMesh = targetRig.GetSkeleton().GetRawMesh();

        if (!pSourceRawMesh || !pTargetRawMesh) {
            return false;
        }

        const auto sourceMeshId = sourceRig.GetSkeleton().GetMeshId();
        const auto targetMeshId = targetRig.GetSkeleton().GetMeshId();

        if (sourceMeshId == SR_ID_INVALID || targetMeshId == SR_ID_INVALID) {
            return false;
        }

        auto&& srcScene = pSourceRawMesh->GetSceneStructure();
        auto&& tgtScene = pTargetRawMesh->GetSceneStructure();

        const uint16_t srcNodesCount = srcScene.GetNodesCount();
        const uint16_t tgtNodesCount = tgtScene.GetNodesCount();

        if (srcNodesCount == 0 || tgtNodesCount == 0) {
            return false;
        }

        const SR_MATH_NS::Quaternion rigSkeletonRotation = SR_MATH_NS::Quaternion().NormalizeSafe();

        auto buildRefCSRot = [&rigSkeletonRotation](
            const SR_ANIMATIONS_NS::SkeletonRig& rig,
            const SR_HTYPES_NS::MeshSceneStructure& scene,
            SR_UTILS_NS::Vector<SR_MATH_NS::Quaternion>& refCSRot
        ) {
            const uint16_t nodesCount = scene.GetNodesCount();
            refCSRot.resize(nodesCount);

            for (uint16_t i = 0; i < nodesCount; ++i) {
                auto&& node = scene.GetNodeByIndex(i);

                SR_MATH_NS::Quaternion refLocalR = node.localTransform.rotation;

                SR_MATH_NS::DecomposedMatrix poseOverride;
                if (rig.TryGetRetargetPoseLocal(node.name, poseOverride)) {
                    refLocalR = poseOverride.rotation;
                }

                if (node.parent.has_value()) {
                    const uint16_t parent = node.parent.value();
                    refCSRot[i] = (refCSRot[parent] * refLocalR).NormalizeSafe();
                }
                else {
                    refCSRot[i] = (rigSkeletonRotation * refLocalR).NormalizeSafe();
                }
            }
        };

        buildRefCSRot(sourceRig, srcScene, mapping.sourceReferenceRotations);
        buildRefCSRot(targetRig, tgtScene, mapping.targetReferenceRotations);

        /// Precompute node depths for chain ordering (import order guarantees parent < child).
        auto buildNodeDepth = [](const SR_HTYPES_NS::MeshSceneStructure& scene) -> SR_UTILS_NS::Vector<uint32_t> {
            const uint16_t n = scene.GetNodesCount();
            SR_UTILS_NS::Vector<uint32_t> depth;
            depth.resize(n);
            for (uint16_t i = 0; i < n; ++i) {
                auto&& node = scene.GetNodeByIndex(i);
                if (node.parent.has_value()) {
                    const uint16_t parent = node.parent.value();
                    depth[i] = parent < i ? (depth[parent] + 1u) : 0u;
                }
                else {
                    depth[i] = 0u;
                }
            }
            return depth;
        };

        const auto srcNodeDepth = buildNodeDepth(srcScene);
        const auto tgtNodeDepth = buildNodeDepth(tgtScene);

        auto orderChainNodesByDepth = [](
                const SR_HTYPES_NS::RawMesh& rawMesh,
                uint32_t meshId,
                const SR_UTILS_NS::Vector<uint32_t>& nodeDepth,
                const SR_ANIMATIONS_NS::SkeletonRigBoneChain& chain
        ) -> SR_UTILS_NS::Vector<uint16_t> {
            SR_UTILS_NS::Vector<uint16_t> nodes;
            nodes.reserve(chain.bones.size());

            for (auto&& bone : chain.bones) {
                auto&& info = rawMesh.GetBoneInfo(meshId, bone.name);
                if (info.nodeIndex.has_value()) {
                    nodes.emplace_back(info.nodeIndex.value());
                }
            }

            std::sort(nodes.begin(), nodes.end(), [&](uint16_t a, uint16_t b) {
                return nodeDepth[a] < nodeDepth[b];
            });

            nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
            return nodes;
        };

        /// Map target node -> source node using humanoid chains, proportionally along chain depth. The first chain wins.
        mapping.targetToSourceNode.assign(tgtNodesCount, SR_UINT16_MAX);

        SR_UTILS_NS::EnumReflector::ForEach<SR_ANIMATIONS_NS::HumanoidBoneType>([&](SR_ANIMATIONS_NS::HumanoidBoneType type) {
            if (type == SR_ANIMATIONS_NS::HumanoidBoneType::Unknown) {
                return;
            }

            const SR_UTILS_NS::StringAtom key = SR_UTILS_NS::EnumReflector::ToStringAtom(type);
            auto&& pSrcChain = sourceRig.GetBoneChain(key);
            auto&& pTgtChain = targetRig.GetBoneChain(key);
            if (!pSrcChain || !pTgtChain) {
                return;
            }

            auto srcNodes = orderChainNodesByDepth(*pSourceRawMesh, sourceMeshId, srcNodeDepth, *pSrcChain);
            auto tgtNodes = orderChainNodesByDepth(*pTargetRawMesh, targetMeshId, tgtNodeDepth, *pTgtChain);

            if (srcNodes.empty() || tgtNodes.empty()) {
                return;
            }

            const float denomT = static_cast<float>(SR_MAX(1, static_cast<int32_t>(tgtNodes.size()) - 1));
            const float denomS = static_cast<float>(SR_MAX(1, static_cast<int32_t>(srcNodes.size()) - 1));

            for (uint32_t k = 0; k < tgtNodes.size(); ++k) {
                const float s = static_cast<float>(k) / denomT;
                const uint32_t j = static_cast<uint32_t>(std::round(s * denomS));

                const uint16_t tgtNode = tgtNodes[k];
                const uint16_t srcNode = srcNodes[SR_MIN(j, static_cast<uint32_t>(srcNodes.size() - 1))];

                if (tgtNode < mapping.targetToSourceNode.size() && mapping.targetToSourceNode[tgtNode] == SR_UINT16_MAX) {
                    mapping.targetToSourceNode[tgtNode] = srcNode;
                }
            }
        });

        /// Translation retarget only for hips root (avoid stretching).
        static const auto hipsKey = SR_UTILS_NS::EnumReflector::ToStringAtom(SR_ANIMATIONS_NS::HumanoidBoneType::Hips);
        if (auto&& pTgtHips = targetRig.GetBoneChain(hipsKey)) {
            auto tgtNodes = orderChainNodesByDepth(*pTargetRawMesh, targetMeshId, tgtNodeDepth, *pTgtHips);
            if (!tgtNodes.empty()) {
                mapping.translationNode = tgtNodes.front();
            }
        }

        mapping.pSourceScene = &srcScene;
        mapping.pTargetScene = &tgtScene;

        return true;
    }

    void RetargetReferencePoseDeltaAlgorithm::ApplyFrame(RetargetReferencePoseDeltaAlgorithmState::RetargetFrameContext& context, const RetargetReferencePoseDeltaAlgorithmState::RetargetFrameMapping& mapping) {
        SR_TRACY_ZONE;

        if (!mapping.pSourceScene || !mapping.pTargetScene) {
            return;
        }

        auto&& srcScene = *mapping.pSourceScene;
        auto&& tgtScene = *mapping.pTargetScene;
        auto&& srcRefCSRot = mapping.sourceReferenceRotations;
        auto&& tgtRefCSRot = mapping.targetReferenceRotations;

        const auto sourceSkeletonWorldRot = context.pSourceSkeleton->GetGameObject()->GetTransform()->GetGlobalRotation();
        const auto targetSkeletonWorldRot = context.pTargetSkeleton->GetGameObject()->GetTransform()->GetGlobalRotation();

        const auto tgtNodesCount = static_cast<uint16_t>(mapping.targetToSourceNode.size());

        /// Apply in target import order (parent index < child index) so parent rotations are updated first.
        for (uint16_t tgtNode = 0; tgtNode < tgtNodesCount; ++tgtNode) {
            const uint16_t srcNode = mapping.targetToSourceNode[tgtNode];
            if (srcNode == SR_UINT16_MAX) {
                continue;
            }

            auto&& tgtNodeDesc = tgtScene.GetNodeByIndex(tgtNode);
            auto&& srcNodeDesc = srcScene.GetNodeByIndex(srcNode);

            auto&& pTargetBone = context.pTargetSkeleton->GetBone(tgtNodeDesc.name);
            auto&& pSourceBone = context.pSourceSkeleton->GetBone(srcNodeDesc.name);

            if (!pTargetBone || !pSourceBone) {
                continue;
            }

            if (tgtNode == mapping.translationNode) {
                SR_MATH_NS::Matrix4x4 sourceGlobalMatrix = pSourceBone->GetGameObject()->GetTransform()->GetMatrix();
                SR_MATH_NS::FVector3 sourceGlobalTranslation = sourceGlobalMatrix.GetTranslation();
                SR_MATH_NS::Matrix4x4 targetGlobalParentMatrix = pTargetBone->GetGameObject()->GetParentTransform()->GetMatrix();
                SR_MATH_NS::Matrix4x4 targetLocalMatrix = targetGlobalParentMatrix.Inverse() * SR_MATH_NS::Matrix4x4(sourceGlobalTranslation, SR_MATH_NS::Quaternion::Identity(), SR_MATH_NS::FVector3::One());
                pTargetBone->GetGameObject()->GetTransform()->SetTranslation(targetLocalMatrix.GetTranslation() + context.targetHipsOffset / context.scaleFactor);
            }

            if (srcNode >= srcRefCSRot.size() || tgtNode >= tgtRefCSRot.size()) {
                continue;
            }

            const SR_MATH_NS::Quaternion srcRefWorld = (sourceSkeletonWorldRot * srcRefCSRot[srcNode]).NormalizeSafe();
            const SR_MATH_NS::Quaternion tgtRefWorld = (targetSkeletonWorldRot * tgtRefCSRot[tgtNode]).NormalizeSafe();

            const SR_MATH_NS::Quaternion srcWorld = pSourceBone->GetGameObject()->GetTransform()->GetGlobalRotation().NormalizeSafe();
            const SR_MATH_NS::Quaternion deltaWorld = (srcWorld * srcRefWorld.Inverse()).NormalizeSafe();
            const SR_MATH_NS::Quaternion desiredWorld = (deltaWorld * tgtRefWorld).NormalizeSafe();

            const SR_MATH_NS::Quaternion targetParentWorld = pTargetBone->GetGameObject()->GetParentTransform()->GetGlobalRotation().NormalizeSafe();
            SR_MATH_NS::Quaternion desiredTargetLocal = (targetParentWorld.Inverse() * desiredWorld).NormalizeSafe();

            auto&& state = context.rotationFollowStates[tgtNodeDesc.name];
            if (state.hasLastLocal && SR_MATH_NS::Quaternion::Dot(desiredTargetLocal, state.lastLocal) < 0.f) {
                desiredTargetLocal = -desiredTargetLocal;
            }
            state.lastLocal = desiredTargetLocal;
            state.hasLastLocal = true;

            pTargetBone->GetGameObject()->GetTransform()->SetRotation(desiredTargetLocal);
        }
    }

    void RetargetReferencePoseDeltaAlgorithm::ApplyAnimation(const RetargetAnimationContext& context) const {
        SR_TRACY_ZONE;

        auto&& state = GetState();
        context.pSourceSkeleton->ApplyPose(state.pose, state.animatedBones, m_animationTolerance / 1000.f / 1000.f);
    }

    void RetargetReferencePoseDeltaAlgorithm::ClearState() const {
        auto&& state = GetState();

        state.animationTime = 0.f;
        state.rotationFollowStates.clear();
        state.channelBones.clear();
        state.channelHints.clear();
        state.animatedBones.clear();
        state.pose.SetBonesCount(0);
        state.boneChannels.clear();
        state.mapping.targetToSourceNode.clear();
        state.mapping.pSourceScene = nullptr;
        state.mapping.pTargetScene = nullptr;
    }
}
