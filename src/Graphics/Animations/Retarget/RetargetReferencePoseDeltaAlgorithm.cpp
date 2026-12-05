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
        BuildFrameMapping(*context.pSourceSkeleton, *context.pTargetSkeleton, state.mapping, &context);

        RetargetReferencePoseDeltaAlgorithmState::RetargetFrameContext frameContext(state.rotationFollowStates);
        frameContext.pSourceSkeleton = context.pSourceSkeleton;
        frameContext.pTargetSkeleton = context.pTargetSkeleton;
        frameContext.targetHipsOffset = m_targetHipsOffset;
        frameContext.scaleFactor = m_scaleFactor;
        frameContext.pMapping = &state.mapping;

        auto&& mapping = state.mapping;
        const auto targetNodesCount = static_cast<uint16_t>(mapping.targetToSourceNode.size());

        if (mapping.pTargetScene) {
            for (uint16_t node = 0; node < targetNodesCount && node < mapping.targetAlignmentErrors.size(); ++node) {
                if (mapping.targetAlignmentErrors[node] > m_alignmentWarningAngle) {
                    SR_WARN("RetargetReferencePoseDeltaAlgorithm::Retarget() : rest directions of bone \"{}\" differ from source bone \"{}\" by {} degrees after alignment, the bones are probably mapped wrong!",
                        mapping.pTargetScene->GetNodeByIndex(node).name,
                        mapping.pSourceScene->GetNodeByIndex(mapping.targetToSourceNode[node]).name,
                        mapping.targetAlignmentErrors[node]
                    );
                }
            }
        }

        /// FK переносит повороты источника точно, поэтому отличие от него вносит только IK-коррекция
        const bool hasIKCorrection = context.pProfile && context.pProfile->IKCorrection && mapping.pTargetScene;
        SR_UTILS_NS::Vector<Bone*> correctedBones;
        SR_UTILS_NS::Vector<SR_MATH_NS::Quaternion> transferredRotations;
        SR_UTILS_NS::Vector<float_t> maxCorrections;
        SR_UTILS_NS::Vector<float_t> maxCorrectionTimes;
        if (hasIKCorrection) {
            correctedBones.assign(targetNodesCount, nullptr);
            transferredRotations.assign(targetNodesCount, SR_MATH_NS::Quaternion::Identity());
            maxCorrections.assign(targetNodesCount, 0.f);
            maxCorrectionTimes.assign(targetNodesCount, 0.f);

            for (uint16_t node = 0; node < targetNodesCount; ++node) {
                if (mapping.targetToSourceNode[node] != SR_UINT16_MAX) {
                    correctedBones[node] = context.pTargetSkeleton->GetBone(mapping.pTargetScene->GetNodeByIndex(node).name);
                }
            }
        }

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

            if (hasIKCorrection) {
                for (uint16_t node = 0; node < targetNodesCount; ++node) {
                    if (auto&& pBone = correctedBones[node]) {
                        transferredRotations[node] = pBone->GetGameObject()->GetTransform()->GetQuaternion().NormalizeSafe();
                    }
                }

                context.pProfile->IKCorrection->Apply(context);

                for (uint16_t node = 0; node < targetNodesCount; ++node) {
                    if (auto&& pBone = correctedBones[node]) {
                        const SR_MATH_NS::Quaternion corrected = pBone->GetGameObject()->GetTransform()->GetQuaternion().NormalizeSafe();
                        const float_t dot = SR_MATH_NS::Abs(SR_MATH_NS::Quaternion::Dot(transferredRotations[node], corrected));
                        const float_t correction = static_cast<float_t>(SR_DEG(2.f * SR_ACOS(SR_MIN(dot, 1.f))));
                        if (correction > maxCorrections[node]) {
                            maxCorrections[node] = correction;
                            maxCorrectionTimes[node] = time;
                        }
                    }
                }
            }

            SaveFrameToAnimation(context, frame, bakedFramesCount, time);
        }

        for (uint16_t node = 0; node < maxCorrections.size(); ++node) {
            if (maxCorrections[node] > m_correctionWarningAngle) {
                SR_WARN("RetargetReferencePoseDeltaAlgorithm::Retarget() : IK correction turns bone \"{}\" by {} degrees from the transferred rotation at {} s, proportions of its chain differ too much from the source!",
                    mapping.pTargetScene->GetNodeByIndex(node).name,
                    maxCorrections[node],
                    maxCorrectionTimes[node]
                );
            }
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

        /// длины костей скелета клипа: позиции костей источника должны соответствовать ключам трансляции клипа
        auto&& translations = state.pose.GetTranslations();
        for (auto&& [boneName, translation] : context.sourceRestTranslations) {
            const uint16_t boneIndex = pSkeleton->GetAnimationBoneIndex(boneName);
            if (boneIndex >= bonesCount) {
                continue;
            }
            translations[boneIndex] = translation;
            state.animatedBones[boneIndex] |= AnimationPoseComponent::Translation;
        }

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

    bool RetargetReferencePoseDeltaAlgorithm::BuildFrameMapping(
        const Skeleton& sourceSkeleton,
        const Skeleton& targetSkeleton,
        RetargetReferencePoseDeltaAlgorithmState::RetargetFrameMapping& mapping,
        const RetargetAnimationContext* pSourceContext
    ) {
        SR_TRACY_ZONE;

        mapping.targetToSourceNode.clear();
        mapping.targetToSourceBlendNode.clear();
        mapping.targetToSourceBlendWeights.clear();
        mapping.targetAlignments.clear();
        mapping.targetAlignmentErrors.clear();
        mapping.pSourceScene = nullptr;
        mapping.pTargetScene = nullptr;
        mapping.translationNode = SR_UINT16_MAX;
        mapping.translationScale = 1.f;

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

        /// Корневой узел скелета - GameObject скелета: его локальный трансформ из файла заменён трансформом GameObject (worldSettings rig)
        auto buildRest = [](
            const SR_ANIMATIONS_NS::SkeletonRig& rig,
            const SR_HTYPES_NS::MeshSceneStructure& scene,
            const RetargetAnimationContext* pContext,
            const SR_MATH_NS::Matrix4x4& skeletonMatrix,
            SR_UTILS_NS::Vector<SR_MATH_NS::Quaternion>& rotations,
            SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& worldPositions
        ) {
            const uint16_t nodesCount = scene.GetNodesCount();
            rotations.resize(nodesCount);
            worldPositions.resize(nodesCount);

            SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4> worldMatrices;
            worldMatrices.resize(nodesCount);

            for (uint16_t i = 0; i < nodesCount; ++i) {
                auto&& node = scene.GetNodeByIndex(i);

                if (!node.parent.has_value()) {
                    rotations[i] = SR_MATH_NS::Quaternion::Identity();
                    worldMatrices[i] = skeletonMatrix;
                    worldPositions[i] = skeletonMatrix.GetTranslation();
                    continue;
                }

                SR_MATH_NS::Quaternion localRotation = node.localTransform.rotation;
                SR_MATH_NS::FVector3 localTranslation = node.localTransform.translation;

                SR_MATH_NS::DecomposedMatrix poseOverride;
                if (rig.TryGetRetargetPoseLocal(node.name, poseOverride)) {
                    localRotation = poseOverride.rotation;
                }

                if (pContext) {
                    if (auto&& pIt = pContext->sourceRestRotations.find(node.name); pIt != pContext->sourceRestRotations.end()) {
                        localRotation = pIt->second;
                    }
                    if (auto&& pIt = pContext->sourceRestTranslations.find(node.name); pIt != pContext->sourceRestTranslations.end()) {
                        localTranslation = pIt->second;
                    }
                }

                const uint16_t parent = node.parent.value();
                rotations[i] = (rotations[parent] * localRotation).NormalizeSafe();
                worldMatrices[i] = worldMatrices[parent] * SR_MATH_NS::Matrix4x4(localTranslation, localRotation, node.localTransform.scale);
                worldPositions[i] = worldMatrices[i].GetTranslation();
            }
        };

        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> srcRestPositions;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> tgtRestPositions;

        buildRest(sourceRig, srcScene, pSourceContext, sourceSkeleton.GetGameObject()->GetTransform()->GetMatrix(), mapping.sourceReferenceRotations, srcRestPositions);
        buildRest(targetRig, tgtScene, nullptr, targetSkeleton.GetGameObject()->GetTransform()->GetMatrix(), mapping.targetReferenceRotations, tgtRestPositions);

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
        mapping.targetToSourceBlendNode.assign(tgtNodesCount, SR_UINT16_MAX);
        mapping.targetToSourceBlendWeights.assign(tgtNodesCount, 0.f);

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
                const float_t sourcePosition = static_cast<float_t>(k) / denomT * denomS;
                const uint32_t j = SR_MIN(static_cast<uint32_t>(std::round(sourcePosition)), static_cast<uint32_t>(srcNodes.size() - 1));

                const uint16_t tgtNode = tgtNodes[k];
                if (tgtNode >= mapping.targetToSourceNode.size() || mapping.targetToSourceNode[tgtNode] != SR_UINT16_MAX) {
                    continue;
                }

                mapping.targetToSourceNode[tgtNode] = srcNodes[j];

                /// без интерполяции несколько костей цели на одной кости источника получают один мировой поворот,
                /// и изгиб цепочки источника собирается в одном суставе цели
                const float_t offset = sourcePosition - static_cast<float_t>(j);
                const int32_t blendIndex = static_cast<int32_t>(j) + (offset > 0.f ? 1 : -1);
                if (SR_MATH_NS::Abs(offset) > 0.001f && blendIndex >= 0 && blendIndex < static_cast<int32_t>(srcNodes.size())) {
                    mapping.targetToSourceBlendNode[tgtNode] = srcNodes[blendIndex];
                    mapping.targetToSourceBlendWeights[tgtNode] = SR_MATH_NS::Abs(offset);
                }
            }
        });

        BuildAlignments(srcScene, tgtScene, srcRestPositions, tgtRestPositions, mapping);

        /// Translation retarget only for hips root (avoid stretching).
        static const auto hipsKey = SR_UTILS_NS::EnumReflector::ToStringAtom(SR_ANIMATIONS_NS::HumanoidBoneType::Hips);
        if (auto&& pTgtHips = targetRig.GetBoneChain(hipsKey)) {
            auto tgtNodes = orderChainNodesByDepth(*pTargetRawMesh, targetMeshId, tgtNodeDepth, *pTgtHips);
            if (!tgtNodes.empty() && mapping.targetToSourceNode[tgtNodes.front()] != SR_UINT16_MAX) {
                mapping.translationNode = tgtNodes.front();
                mapping.targetRestTranslation = tgtRestPositions[mapping.translationNode];
                mapping.sourceRestTranslation = srcRestPositions[mapping.targetToSourceNode[mapping.translationNode]];
            }
        }

        /// Смещение бёдер масштабируется длиной ног: от неё зависит высота бёдер над опорой
        auto calculateLegLength = [&](
            const SR_ANIMATIONS_NS::SkeletonRig& rig,
            const SR_HTYPES_NS::RawMesh& rawMesh,
            uint32_t meshId,
            const SR_UTILS_NS::Vector<uint32_t>& nodeDepth,
            const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& restPositions
        ) -> float_t {
            static const std::array<std::array<SR_ANIMATIONS_NS::HumanoidBoneType, 3>, 2> legs = {{
                { SR_ANIMATIONS_NS::HumanoidBoneType::LeftUpperLeg, SR_ANIMATIONS_NS::HumanoidBoneType::LeftLowerLeg, SR_ANIMATIONS_NS::HumanoidBoneType::LeftFoot },
                { SR_ANIMATIONS_NS::HumanoidBoneType::RightUpperLeg, SR_ANIMATIONS_NS::HumanoidBoneType::RightLowerLeg, SR_ANIMATIONS_NS::HumanoidBoneType::RightFoot }
            }};

            for (auto&& leg : legs) {
                std::array<uint16_t, 3> nodes = { SR_UINT16_MAX, SR_UINT16_MAX, SR_UINT16_MAX };
                for (uint32_t i = 0; i < leg.size(); ++i) {
                    if (auto&& pChain = rig.GetBoneChain(SR_UTILS_NS::EnumReflector::ToStringAtom(leg[i]))) {
                        auto&& chainNodes = orderChainNodesByDepth(rawMesh, meshId, nodeDepth, *pChain);
                        if (!chainNodes.empty()) {
                            nodes[i] = chainNodes.front();
                        }
                    }
                }

                if (nodes[0] == SR_UINT16_MAX || nodes[1] == SR_UINT16_MAX || nodes[2] == SR_UINT16_MAX) {
                    continue;
                }

                return (restPositions[nodes[1]] - restPositions[nodes[0]]).Magnitude() + (restPositions[nodes[2]] - restPositions[nodes[1]]).Magnitude();
            }

            return 0.f;
        };

        const float_t sourceLegLength = calculateLegLength(sourceRig, *pSourceRawMesh, sourceMeshId, srcNodeDepth, srcRestPositions);
        const float_t targetLegLength = calculateLegLength(targetRig, *pTargetRawMesh, targetMeshId, tgtNodeDepth, tgtRestPositions);
        if (sourceLegLength > SR_BIG_EPSILON && targetLegLength > SR_BIG_EPSILON) {
            mapping.translationScale = targetLegLength / sourceLegLength;
        }

        mapping.pSourceScene = &srcScene;
        mapping.pTargetScene = &tgtScene;

        return true;
    }

    void RetargetReferencePoseDeltaAlgorithm::BuildAlignments(
        const SR_HTYPES_NS::MeshSceneStructure& sourceScene,
        const SR_HTYPES_NS::MeshSceneStructure& targetScene,
        const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& sourceRestPositions,
        const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& targetRestPositions,
        RetargetReferencePoseDeltaAlgorithmState::RetargetFrameMapping& mapping
    ) {
        SR_TRACY_ZONE;

        const auto targetNodesCount = static_cast<uint16_t>(mapping.targetToSourceNode.size());
        mapping.targetAlignments.assign(targetNodesCount, SR_MATH_NS::Quaternion::Identity());
        mapping.targetAlignmentErrors.assign(targetNodesCount, 0.f);

        SR_UTILS_NS::Vector<SR_UTILS_NS::Vector<uint16_t>> targetChildren;
        targetChildren.resize(targetNodesCount);
        for (uint16_t i = 0; i < targetNodesCount; ++i) {
            auto&& node = targetScene.GetNodeByIndex(i);
            if (node.parent.has_value() && node.parent.value() < targetNodesCount) {
                targetChildren[node.parent.value()].emplace_back(i);
            }
        }

        auto isSourceDescendant = [&sourceScene](uint16_t node, uint16_t ancestor) {
            uint16_t current = node;
            while (true) {
                auto&& sceneNode = sourceScene.GetNodeByIndex(current);
                if (!sceneNode.parent.has_value()) {
                    return false;
                }
                current = sceneNode.parent.value();
                if (current == ancestor) {
                    return true;
                }
            }
        };

        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> fromDirections;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> toDirections;
        SR_UTILS_NS::Vector<uint16_t> stack;

        /// родитель импортирован раньше потомка: выравнивание предка уже посчитано
        for (uint16_t targetNode = 0; targetNode < targetNodesCount; ++targetNode) {
            const uint16_t sourceNode = mapping.targetToSourceNode[targetNode];
            if (sourceNode == SR_UINT16_MAX) {
                continue;
            }

            fromDirections.clear();
            toDirections.clear();
            stack.clear();
            for (auto&& child : targetChildren[targetNode]) {
                stack.emplace_back(child);
            }

            /// несопоставленные узлы и узлы, сопоставленные той же кости источника, прозрачны
            while (!stack.empty()) {
                const uint16_t node = stack.back();
                stack.pop_back();

                const uint16_t mappedSource = mapping.targetToSourceNode[node];
                if (mappedSource != SR_UINT16_MAX && mappedSource != sourceNode) {
                    if (isSourceDescendant(mappedSource, sourceNode)) {
                        const SR_MATH_NS::FVector3 from = targetRestPositions[node] - targetRestPositions[targetNode];
                        const SR_MATH_NS::FVector3 to = sourceRestPositions[mappedSource] - sourceRestPositions[sourceNode];
                        if (from.SqrMagnitude() > SR_EPSILON && to.SqrMagnitude() > SR_EPSILON) {
                            fromDirections.emplace_back(from.Normalized());
                            toDirections.emplace_back(to.Normalized());
                        }
                    }
                    continue;
                }

                for (auto&& child : targetChildren[node]) {
                    stack.emplace_back(child);
                }
            }

            if (!fromDirections.empty()) {
                const SR_MATH_NS::Quaternion alignment = FitAlignment(fromDirections, toDirections);
                mapping.targetAlignments[targetNode] = alignment;

                for (uint32_t i = 0; i < fromDirections.size(); ++i) {
                    const float_t error = SR_MATH_NS::FVector3::Angle(alignment * fromDirections[i], toDirections[i]);
                    mapping.targetAlignmentErrors[targetNode] = SR_MAX(mapping.targetAlignmentErrors[targetNode], error);
                }
                continue;
            }

            uint16_t current = targetNode;
            while (targetScene.GetNodeByIndex(current).parent.has_value()) {
                current = targetScene.GetNodeByIndex(current).parent.value();
                if (mapping.targetToSourceNode[current] != SR_UINT16_MAX) {
                    mapping.targetAlignments[targetNode] = mapping.targetAlignments[current];
                    break;
                }
            }
        }
    }

    SR_MATH_NS::Quaternion RetargetReferencePoseDeltaAlgorithm::FitAlignment(const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& from, const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& to) {
        SR_MATH_NS::FVector3 fromSum = SR_MATH_NS::FVector3::Zero();
        SR_MATH_NS::FVector3 toSum = SR_MATH_NS::FVector3::Zero();
        for (uint32_t i = 0; i < from.size(); ++i) {
            fromSum += from[i];
            toSum += to[i];
        }

        /// при большом разбросе направлений (кость с потомками в разные стороны) их сумма неустойчива, первичным берётся первое
        const float_t stableSumLength = static_cast<float_t>(from.size()) * 0.5f;
        SR_MATH_NS::FVector3 primaryFrom = from.front();
        SR_MATH_NS::FVector3 primaryTo = to.front();
        if (fromSum.Magnitude() > stableSumLength && toSum.Magnitude() > stableSumLength) {
            primaryFrom = fromSum.Normalized();
            primaryTo = toSum.Normalized();
        }

        const SR_MATH_NS::Quaternion swing = SR_MATH_NS::Quaternion::FromToRotation(primaryFrom, primaryTo).NormalizeSafe();

        /// направления почти вдоль первичного не определяют кручение, их вклад мал по весу
        float_t sinSum = 0.f;
        float_t cosSum = 0.f;
        for (uint32_t i = 0; i < from.size(); ++i) {
            SR_MATH_NS::FVector3 swungFrom = (swing * from[i]).ProjectOnPlane(primaryTo);
            SR_MATH_NS::FVector3 projectedTo = to[i].ProjectOnPlane(primaryTo);

            const float_t swungFromLength = swungFrom.Magnitude();
            const float_t projectedToLength = projectedTo.Magnitude();
            if (swungFromLength < SR_BIG_EPSILON || projectedToLength < SR_BIG_EPSILON) {
                continue;
            }

            swungFrom /= swungFromLength;
            projectedTo /= projectedToLength;

            const float_t weight = swungFromLength * projectedToLength;
            cosSum += weight * SR_MATH_NS::FVector3::Dot(swungFrom, projectedTo);
            sinSum += weight * SR_MATH_NS::FVector3::Dot(SR_MATH_NS::FVector3::Cross(swungFrom, projectedTo), primaryTo);
        }

        SR_MATH_NS::Quaternion alignment = swing;
        if (sinSum * sinSum + cosSum * cosSum > SR_EPSILON) {
            const float_t twistAngle = static_cast<float_t>(SR_DEG(SR_ATAN2(sinSum, cosSum)));
            alignment = (SR_MATH_NS::Quaternion::AngleAxis(twistAngle, primaryTo) * swing).NormalizeSafe();
        }

        if (from.size() < 2) {
            return alignment;
        }

        /// Первичное направление совмещается точно в ущерб остальным: у таза при другой ширине бёдер это наклоняет его вбок.
        /// Поэтому поворот уточняется по наименьшим квадратам для всех направлений (метод Хорна): собственный вектор
        /// матрицы N с наибольшим собственным числом, степенной итерацией от приближения выше. Сдвиг на число
        /// направлений делает собственные числа неотрицательными, иначе итерация сходится к наибольшему по модулю
        float_t sxx = 0.f, sxy = 0.f, sxz = 0.f;
        float_t syx = 0.f, syy = 0.f, syz = 0.f;
        float_t szx = 0.f, szy = 0.f, szz = 0.f;
        for (uint32_t i = 0; i < from.size(); ++i) {
            auto&& a = from[i];
            auto&& b = to[i];
            sxx += a.x * b.x; sxy += a.x * b.y; sxz += a.x * b.z;
            syx += a.y * b.x; syy += a.y * b.y; syz += a.y * b.z;
            szx += a.z * b.x; szy += a.z * b.y; szz += a.z * b.z;
        }

        const float_t shift = static_cast<float_t>(from.size());
        const std::array<std::array<float_t, 4>, 4> matrix = {{
            { sxx + syy + szz + shift, syz - szy, szx - sxz, sxy - syx },
            { syz - szy, sxx - syy - szz + shift, sxy + syx, szx + sxz },
            { szx - sxz, sxy + syx, -sxx + syy - szz + shift, syz + szy },
            { sxy - syx, szx + sxz, syz + szy, -sxx - syy + szz + shift }
        }};

        std::array<float_t, 4> vector = { alignment.w, alignment.x, alignment.y, alignment.z };
        for (uint32_t iteration = 0; iteration < 64; ++iteration) {
            std::array<float_t, 4> next = { 0.f, 0.f, 0.f, 0.f };
            float_t lengthSquared = 0.f;
            for (uint32_t row = 0; row < 4; ++row) {
                for (uint32_t column = 0; column < 4; ++column) {
                    next[row] += matrix[row][column] * vector[column];
                }
                lengthSquared += next[row] * next[row];
            }

            if (lengthSquared < SR_EPSILON) {
                return alignment;
            }

            const float_t inverseLength = 1.f / SR_SQRT(lengthSquared);
            for (uint32_t row = 0; row < 4; ++row) {
                vector[row] = next[row] * inverseLength;
            }
        }

        return SR_MATH_NS::Quaternion::WXYZ(vector[0], vector[1], vector[2], vector[3]).NormalizeSafe();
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
                const SR_MATH_NS::FVector3 sourceGlobalTranslation = pSourceBone->GetGameObject()->GetTransform()->GetMatrix().GetTranslation();
                const SR_MATH_NS::FVector3 targetGlobalTranslation = mapping.targetRestTranslation + (sourceGlobalTranslation - mapping.sourceRestTranslation) * mapping.translationScale;
                SR_MATH_NS::Matrix4x4 targetGlobalParentMatrix = pTargetBone->GetGameObject()->GetParentTransform()->GetMatrix();
                SR_MATH_NS::Matrix4x4 targetLocalMatrix = targetGlobalParentMatrix.Inverse() * SR_MATH_NS::Matrix4x4(targetGlobalTranslation, SR_MATH_NS::Quaternion::Identity(), SR_MATH_NS::FVector3::One());
                pTargetBone->GetGameObject()->GetTransform()->SetTranslation(targetLocalMatrix.GetTranslation() + context.targetHipsOffset / context.scaleFactor);
            }

            if (srcNode >= srcRefCSRot.size() || tgtNode >= tgtRefCSRot.size() || tgtNode >= mapping.targetAlignments.size()) {
                continue;
            }

            const SR_MATH_NS::Quaternion srcRefWorld = (sourceSkeletonWorldRot * srcRefCSRot[srcNode]).NormalizeSafe();
            const SR_MATH_NS::Quaternion tgtRefWorld = (targetSkeletonWorldRot * tgtRefCSRot[tgtNode]).NormalizeSafe();

            /// rest цели, выровненный под rest источника: в нём кости цели смотрят туда же, куда кости источника в его rest
            const SR_MATH_NS::Quaternion tgtAlignedRefWorld = (mapping.targetAlignments[tgtNode] * tgtRefWorld).NormalizeSafe();

            const SR_MATH_NS::Quaternion srcWorld = pSourceBone->GetGameObject()->GetTransform()->GetGlobalRotation().NormalizeSafe();
            SR_MATH_NS::Quaternion deltaWorld = (srcWorld * srcRefWorld.Inverse()).NormalizeSafe();

            const uint16_t blendNode = tgtNode < mapping.targetToSourceBlendNode.size() ? mapping.targetToSourceBlendNode[tgtNode] : SR_UINT16_MAX;
            if (blendNode < srcRefCSRot.size()) {
                if (auto&& pBlendBone = context.pSourceSkeleton->GetBone(srcScene.GetNodeByIndex(blendNode).name)) {
                    const SR_MATH_NS::Quaternion blendRefWorld = (sourceSkeletonWorldRot * srcRefCSRot[blendNode]).NormalizeSafe();
                    const SR_MATH_NS::Quaternion blendWorld = pBlendBone->GetGameObject()->GetTransform()->GetGlobalRotation().NormalizeSafe();
                    const SR_MATH_NS::Quaternion blendDeltaWorld = (blendWorld * blendRefWorld.Inverse()).NormalizeSafe();
                    deltaWorld = SR_MATH_NS::Quaternion::Slerp(deltaWorld, blendDeltaWorld, mapping.targetToSourceBlendWeights[tgtNode]).NormalizeSafe();
                }
            }

            const SR_MATH_NS::Quaternion desiredWorld = (deltaWorld * tgtAlignedRefWorld).NormalizeSafe();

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
        state.mapping.targetToSourceBlendNode.clear();
        state.mapping.targetToSourceBlendWeights.clear();
        state.mapping.targetAlignments.clear();
        state.mapping.targetAlignmentErrors.clear();
        state.mapping.pSourceScene = nullptr;
        state.mapping.pTargetScene = nullptr;
    }
}
