//
// Created by Monika on 11.01.2023.
//

#include <Graphics/Animations/Skeleton.h>
#include <Graphics/Render/RenderScene.h>
#include <Graphics/Render/RenderContext.h>
#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Utils/MeshUtils.h>
#include <Graphics/Animations/Bone.h>

#include <Utils/Types/RawMesh.h>
#include <Utils/DebugDraw.h>
#include <Utils/FileSystem/PathDataAccessor.h>
#include <Utils/ECS/Transform3D.h>
#include <Utils/World/Scene.h>
#include <Utils/Common/Features.h>
#include <Utils/Common/StoreUtils.h>
#include <Utils/Common/Bind.h>
#include <Utils/Events/Broadcaster.h>

#include <Codegen/Skeleton.generated.hpp>

#ifdef SR_UTILS_ASSIMP
    #include <assimp/scene.h>
    #include <assimp/postprocess.h>
    #include <assimp/Importer.hpp>
#endif

namespace SR_ANIMATIONS_NS {
    Skeleton::~Skeleton() {
        DisableDebug();
        m_bonesByName.clear();
    }

    Skeleton::Ptr Skeleton::ImportSkeletonFromRawMesh(const SR_HTYPES_NS::RawMesh& rawMesh) {
        auto&& pSkeleton = SR_UTILS_NS::Factory::Instance().Create<SR_ANIMATIONS_NS::Skeleton>();
        if (!pSkeleton) {
            SRHalt0();
            return nullptr;
        }

        SR_HTYPES_NS::RawMeshHolder skeletonHolder;

        skeletonHolder.SetRawMesh(rawMesh.GetThis().DynamicCast<SR_HTYPES_NS::RawMesh>());
        for (uint32_t meshId = 0; meshId < rawMesh.GetMeshesCount(); ++meshId) {
            if (rawMesh.HasBones(meshId)) {
                skeletonHolder.SetMeshId(meshId);
                break;
            }
        }

        pSkeleton->SetRawMesh(skeletonHolder);
        return pSkeleton;
    }

    void Skeleton::OnDestroy() {
        Super::OnDestroy();
    }

    Bone* Skeleton::AddBone(Bone* pParent, const SR_UTILS_NS::StringAtom name, bool recalculate) {
        if ((!pParent && m_rootBone) || (pParent && !m_rootBone)) {
            SRHalt0();
            return nullptr;
        }

        Bone::Ptr pBone = SRNew<Bone>();

        pBone->pRoot = (m_rootBone ? m_rootBone : pBone).Get();
        pBone->pParent = pParent;
        pBone->name = name;

        if (m_rootBone) {
            pParent->bones.emplace_back(pBone);
        }
        else {
            m_rootBone = pBone;
            m_rootBone->InitTreeIfNeed();
        }

        if (recalculate) {
            ReCalculateSkeleton();
        }

        return pBone.Get();
    }

    bool Skeleton::ReCalculateSkeleton() {
        m_bonesByName.clear();
        m_animationBones.clear();
        m_animationBoneIndices.clear();
        m_boneHierarchy.Clear();
        m_isReferencePoseDirty = true;

        SR_HTYPES_NS::RawMesh::Ptr pRawMesh = GetSkeletonRawMesh().GetRawMesh();
        if (!pRawMesh || !pRawMesh->CanBeUsed()) {
            return false;
        }

        if (!GetRootBone() && !TryInitializeBonesFromMesh()) {
            SR_WARN("Skeleton::ReCalculateSkeleton() : root bone is nullptr!");
            return false;
        }

        if (GetRootBone()) {
            GetRootBone()->InitTreeIfNeed();
            GetRootBone()->SetGameObject(GetGameObject());
        }

        m_bonesByName.reserve(SR_HUMANOID_MAX_BONES);

        const SR_HTYPES_NS::Function<void(SR_ANIMATIONS_NS::Bone*, uint16_t)> processBone = [&](SR_ANIMATIONS_NS::Bone* pBone, uint16_t parent) {
            if (!pBone) {
                SRHalt0();
                return;
            }

        #ifdef SR_DEBUG
            if (m_bonesByName.count(pBone->name) == 1) {
                SR_INFO("Skeleton::ReCalculateSkeleton() : bone with name \"{}\" already exists in hash table!", pBone->name);
            }
        #endif

            m_bonesByName.emplace(pBone->name, pBone);
            pBone->ClearErrors();

            uint16_t index = SR_UINT16_MAX;
            if (m_animationBones.size() < SR_UINT16_MAX) {
                index = static_cast<uint16_t>(m_animationBones.size());
                m_animationBoneIndices.emplace(pBone->name, index);
                m_animationBones.emplace_back(pBone);
                m_boneHierarchy.AddBone(pBone->name, parent);
            }

            for (auto&& pSubBone : pBone->bones) {
                processBone(pSubBone.Get(), index);
            }
        };

        processBone(GetRootBone().Get(), SR_UINT16_MAX);

        return true;
    }

    Bone* Skeleton::GetAnimationBone(SR_UTILS_NS::StringAtom name) {
        SR_TRACY_ZONE;
        return GetBone(name);
    }

    uint16_t Skeleton::GetAnimationBoneIndex(SR_UTILS_NS::StringAtom name) const {
        if (auto&& pIt = m_animationBoneIndices.find(name); pIt != m_animationBoneIndices.end()) {
            return pIt->second;
        }
        return SR_UINT16_MAX;
    }

    const AnimationPose& Skeleton::GetReferencePose() {
        if (!m_isReferencePoseDirty) SR_LIKELY_ATTRIBUTE {
            return m_referencePose;
        }

        SR_TRACY_ZONE;

        const uint16_t bonesCount = GetAnimationBonesCount();

        AnimationPose referencePose;
        referencePose.SetBonesCount(bonesCount);

        SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> referencePoseBones;
        referencePoseBones.resize(bonesCount);

        for (uint16_t i = 0; i < bonesCount; ++i) {
            const SR_UTILS_NS::StringAtom name = m_animationBones[i]->name;
            referencePoseBones[i] = name;

            /// кость уже была в позе: её трансформ мог быть изменён анимацией, поэтому берётся прежнее значение
            if (const auto previousIndex = m_referencePoseBones.index_of(name); previousIndex < m_referencePose.GetBonesCount()) {
                referencePose.GetTranslations()[i] = m_referencePose.GetTranslations()[previousIndex];
                referencePose.GetRotations()[i] = m_referencePose.GetRotations()[previousIndex];
                referencePose.GetScales()[i] = m_referencePose.GetScales()[previousIndex];
                continue;
            }

            auto&& pGameObject = m_animationBones[i]->GetGameObject();
            if (!pGameObject) {
                /// без имени значение не переживёт пересборку скелета: появившийся объект кости будет прочитан заново
                referencePoseBones[i] = SR_UTILS_NS::StringAtom();
                referencePose.GetTranslations()[i] = SR_MATH_NS::FVector3::Zero();
                referencePose.GetRotations()[i] = SR_MATH_NS::Quaternion::Identity();
                referencePose.GetScales()[i] = SR_MATH_NS::FVector3::One();
                continue;
            }

            auto&& pTransform = pGameObject->GetTransform();
            referencePose.GetTranslations()[i] = pTransform->GetTranslation();
            referencePose.GetRotations()[i] = pTransform->GetQuaternion();
            referencePose.GetScales()[i] = pTransform->GetScale();
        }

        m_referencePose.CopyFrom(referencePose);
        m_referencePoseBones = std::move(referencePoseBones);
        m_isReferencePoseDirty = false;

        return m_referencePose;
    }

    void Skeleton::CapturePose(AnimationPose& pose) const {
        const uint16_t bonesCount = GetAnimationBonesCount();
        pose.SetBonesCount(bonesCount);

        for (uint16_t i = 0; i < bonesCount; ++i) {
            auto&& pGameObject = m_animationBones[i]->GetGameObject();
            if (!pGameObject) {
                pose.GetTranslations()[i] = SR_MATH_NS::FVector3::Zero();
                pose.GetRotations()[i] = SR_MATH_NS::Quaternion::Identity();
                pose.GetScales()[i] = SR_MATH_NS::FVector3::One();
                continue;
            }

            auto&& pTransform = pGameObject->GetTransform();
            pose.GetTranslations()[i] = pTransform->GetTranslation();
            pose.GetRotations()[i] = pTransform->GetQuaternion();
            pose.GetScales()[i] = pTransform->GetScale();
        }
    }

    void Skeleton::ApplyPose(const AnimationPose& pose, const SR_UTILS_NS::Vector<uint8_t>& animatedBones, float_t tolerance) {
        SR_TRACY_ZONE;

        const auto bonesCount = static_cast<uint16_t>(SR_MIN(SR_MIN(pose.GetBonesCount(), GetAnimationBonesCount()), animatedBones.size()));

        for (uint16_t i = 0; i < bonesCount; ++i) {
            const uint8_t components = animatedBones[i];
            if (components == AnimationPoseComponent::None) {
                continue;
            }

            auto&& pGameObject = m_animationBones[i]->GetGameObject();
            if (!pGameObject) SR_UNLIKELY_ATTRIBUTE {
                continue;
            }

            auto&& pTransform = pGameObject->GetTransform();

            SR_UTILS_NS::Optional<SR_MATH_NS::FVector3> translation;
            SR_UTILS_NS::Optional<SR_MATH_NS::Quaternion> rotation;
            SR_UTILS_NS::Optional<SR_MATH_NS::FVector3> scale;

            if (components & AnimationPoseComponent::Translation) {
                auto&& value = pose.GetTranslations()[i];
                if (!pTransform->GetTranslation().IsEquals(value, tolerance)) {
                    translation = value;
                }
            }

            if (components & AnimationPoseComponent::Rotation) {
                auto&& value = pose.GetRotations()[i].Normalized();
                if (!pTransform->GetQuaternion().IsEquals(value, tolerance)) {
                    rotation = value;
                }
            }

            if (components & AnimationPoseComponent::Scale) {
                auto&& value = pose.GetScales()[i];
                if (!pTransform->GetScale().IsEquals(value, tolerance)) {
                    scale = value;
                }
            }

            if (translation.has_value() || rotation.has_value() || scale.has_value()) {
                pTransform->SetMatrix(translation, rotation, scale);
            }
        }
    }

    Bone* Skeleton::GetBone(SR_UTILS_NS::StringAtom name) {
        SR_TRACY_ZONE;

        if (auto&& pRoot = GetRootBone()) {
            pRoot->InitTreeIfNeed();
        }

        auto&& pBoneIt = m_bonesByName.find(name);
        if (pBoneIt == m_bonesByName.end()) {
            return nullptr;
        }

        return pBoneIt->second;
    }

    void Skeleton::OnEnable() {
        m_prepareFrameSubscription = SR_UTILS_NS::Broadcaster::Instance().Subscribe(SR_UTILS_NS::Events::EVENT_ON_PREPARE_FRAME, SR_UTILS_NS::Bind(&Skeleton::UpdateBonesSSBO, this));
    }

    void Skeleton::OnDisable() {
        m_prepareFrameSubscription.Reset();
    }

    void Skeleton::OnPostLoad() {
        Super::OnPostLoad();
    }

    void Skeleton::OnAttached() {
        ReCalculateSkeleton();
        ReInitMeshSubscription();

        if (auto&& pScene = TryGetScene()) {
            auto&& pRenderScene = dynamic_cast<SR_GRAPH_NS::RenderScene*>(pScene->GetModule("Render"));
            if (pRenderScene) {
                pRenderScene->SetDirty();
            }
        }

        m_multiFrameSSBOResources = SR_UTILS_NS::Features::Instance().Enabled("MultiFrameSSBOResources", false);

        Super::OnAttached();
    }

    void Skeleton::LateUpdate() {
        if (m_bonesByName.empty()) { /// Update не должен вызываться, если кости ещё не загружены
            return;
        }

        m_dirtyMatrices = true;

        if (m_debugEnabled) {
            UpdateDebug();
        }
        else {
            DisableDebug();
        }

        Super::LateUpdate();
    }

    void Skeleton::CalculateTransforms() {
        SR_TRACY_ZONE;

        static const auto& defaultMesh = SR_HTYPES_NS::MeshSceneStructure::MeshData();
        auto&& skeleton = GetSkeletonRawMesh();
        auto&& mesh = skeleton.IsValidMeshId() ? skeleton.GetRawMesh()->GetMeshData(skeleton.GetMeshId()) : defaultMesh;

        if (!mesh.maxBoneId.has_value()) {
            m_matrices.clear();
            m_transforms.clear();
            m_indices.clear();
            return;
        }

        const uint32_t requiredSize = mesh.maxBoneId.value() + 1;
        m_matrices.resize(requiredSize);
        m_transforms.resize(requiredSize);
        m_indices.resize(requiredSize);

        m_hasInvalidBones = false;
        m_isNeedRecalcTransforms = false;

        uint32_t transformIndex = 0;

        for (auto&& [hashName, boneInfo] : mesh.bones) {
            const uint32_t boneId = boneInfo.boneId.value();
            auto&& pBone = GetBone(hashName);
            if (!pBone) {
                m_transforms[boneId] = nullptr;
                m_hasInvalidBones = true;
                m_indices[transformIndex++] = boneId;
                continue;
            }

            auto&& pGameObject = pBone->GetGameObject();
            m_transforms[boneId] = pGameObject ? SR_UTILS_NS::DynamicPointerCast<SR_UTILS_NS::Transform3D>(pGameObject->GetTransform()) : nullptr;

            m_hasInvalidBones |= !m_transforms[boneId];

            m_indices[transformIndex++] = boneId;
        }
    }

    void Skeleton::DisableDebug() {
        if (m_debugLines.empty()) {
            return;
        }

        for (auto&& [pBone, debugId] : m_debugLines) {
            SR_UTILS_NS::DebugOverlayDraw::Instance().DrawLine(debugId);
        }

        m_debugLines.clear();
    }

    void Skeleton::UpdateBonesSSBO() {
        SR_TRACY_ZONE;
        auto&& skeleton = GetSkeletonRawMesh();
        if (!skeleton.GetRawMesh() || !skeleton.GetRawMesh()->CanBeUsed()) {
            return;
        }

        if (const auto ssbo = GetBonesSSBO(); ssbo != SR_ID_INVALID)  {
            if (auto&& matrices = GetMatrices(); !matrices.empty()) {
                GetPipeline()->UpdateSSBO(ssbo, (void*)matrices.data(), matrices.size() * sizeof(SR_MATH_NS::Matrix4x4));
                UpdatePreviousBonesSSBO(matrices);
            }
        }
    }

    bool Skeleton::IsMotionVectorsEnabled() const {
        auto&& settings = GetRenderContext()->GetActiveGraphicsSettings();
        return settings.motionVectors && settings.postProcess;
    }

    void Skeleton::UpdatePreviousBonesSSBO(const SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4>& matrices) {
        /// Буфер не освобождается: его могут читать командные буферы кадров в полёте
        if (!IsMotionVectorsEnabled()) SR_LIKELY_ATTRIBUTE {
            m_previousMatrices.clear();
            return;
        }

        SR_TRACY_ZONE;

        /// Новый состав костей: буферы другого размера требуют перезаписи командных буферов
        if (m_previousBonesCount != matrices.size()) {
            if (m_previousBonesCount != 0) {
                for (auto&& pSSBO : m_previousBonesSSBO) {
                    pSSBO.Reset();
                }
                GetRenderContext()->SetDirty();
            }
            m_previousBonesCount = static_cast<uint32_t>(matrices.size());
        }

        /// Первый кадр, новый состав костей или кадр после выключения: прошлым считается текущий
        if (m_previousMatrices.size() != matrices.size()) {
            m_previousMatrices = matrices;
        }

        if (const int32_t ssbo = GetPreviousBonesSSBO(); ssbo != SR_ID_INVALID) {
            GetPipeline()->UpdateSSBO(ssbo, (void*)m_previousMatrices.data(), m_previousMatrices.size() * sizeof(SR_MATH_NS::Matrix4x4));
        }
        m_previousMatrices = matrices;
    }

    int32_t Skeleton::GetPreviousBonesSSBO() const noexcept {
        /// Свой буфер на кадр, как у текущих костей: CPU пишет следующий кадр, пока GPU читает прошлые
        const auto frame = m_multiFrameSSBOResources ? GetPipeline()->GetCurrentImageIndex() : 0;
        auto&& pSSBO = m_previousBonesSSBO[frame];

        /// Создаётся при первом запросе: привязка в командном буфере не меняется до его перезаписи
        if (!pSSBO && IsMotionVectorsEnabled()) {
            auto&& matrices = const_cast<Skeleton*>(this)->GetMatrices();
            if (matrices.empty()) {
                return SR_ID_INVALID;
            }
            if (m_previousMatrices.size() != matrices.size()) {
                m_previousMatrices = matrices;
            }
            m_previousBonesCount = static_cast<uint32_t>(matrices.size());
            pSSBO = SR_GRAPH_NS::SSBOInstance::Create<SR_MATH_NS::Matrix4x4>(matrices.size(), SSBOUsage::CPUToGPU);
            pSSBO->UpdateSSBO(m_previousMatrices.data());
        }

        return pSSBO ? pSSBO->GetSSBO() : SR_ID_INVALID;
    }

    void Skeleton::UpdateDebug() {
        if (!GetRootBone()) {
            DisableDebug();
            return;
        }

        for (auto&& [hashName, pBone] : m_bonesByName) {
            if (!pBone->pParent || pBone->pParent == pBone->pRoot) {
                continue;
            }

            if (m_debugLines.count(pBone) == 0) {
                m_debugLines.emplace(pBone, SR_ID_INVALID);
            }

            auto&& debugId = m_debugLines[pBone];

            auto&& pFromGameObject = GetBone(pBone->name)->GetGameObject();
            auto&& pToGameObject = GetBone(pBone->pParent->name)->GetGameObject();

            if (!pFromGameObject || !pToGameObject) {
                continue;
            }

            auto&& fromPos = pFromGameObject->GetTransform()->GetMatrix().GetTranslate();
            auto&& toPos = pToGameObject->GetTransform()->GetMatrix().GetTranslate();

            debugId = SR_UTILS_NS::DebugOverlayDraw::Instance().DrawLine(
                debugId,
                fromPos,
                toPos,
                SR_MATH_NS::FColor(38, 37, 45, 255) / 255.f
            );
        }
    }

    const SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4>& Skeleton::GetOffsets() const noexcept {
        auto&& skeleton = GetSkeletonRawMesh();
        if (auto&& pRawMesh = skeleton.GetRawMesh()) {
            return pRawMesh->GetBoneOffsetMatrices(skeleton.GetMeshId());
        }
        const static SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4> defValue;
        return defValue;
    }

    const SR_UTILS_NS::Vector<SR_MATH_NS::Matrix4x4>& Skeleton::GetMatrices() noexcept {
        if (!m_dirtyMatrices && !m_matrices.empty()) {
            return m_matrices;
        }

        SR_TRACY_ZONE;

        bool wasCalledRecalc = false;

        if (m_isNeedRecalcTransforms) {
            CalculateTransforms();
        }

        for (uint64_t i = 0; i < m_matrices.size(); ++i) {
            const uint32_t index = m_indices[i];

            if (!m_transforms[index]) SR_UNLIKELY_ATTRIBUTE {
                m_isNeedRecalcTransforms = true;

                if (!wasCalledRecalc) {
                    CalculateTransforms();
                    wasCalledRecalc = true;
                }

                if (!m_transforms[index]) {
                    static const auto identityMatrix = SR_MATH_NS::Matrix4x4::Identity();
                    m_matrices[index] = identityMatrix;
                    continue;
                }
            }

            auto&& pTransform = m_transforms[index].Get();
            m_matrices[index] = pTransform->GetMatrix();
        }

        m_dirtyMatrices = false;

        return m_matrices;
    }

    void Skeleton::OnRawMeshChanged() {
        m_isNeedRecalcTransforms = true;
        m_isOffsetsSSBODirty = true;
        m_isBonesSSBODirty = true;
        if (m_offsetsSSBO) {
            m_offsetsSSBO->GetRenderContext()->SetDirty();
        }
        if (IsAttached()) {
            ReCalculateSkeleton();
        }
    }

    void Skeleton::SwitchDebug() {
        m_debugEnabled = !m_debugEnabled;
    }

    void Skeleton::CreateBonesHierarchy() {
        bool rootInited = false;
        ForEachBone([this, &rootInited](Bone& bone) {
            if (!bone.pParent) {
                bone.SetGameObject(GetGameObject());
                rootInited = true;
            }
            else {
                bone.SetGameObject(bone.pParent->GetGameObject()->CreateChild(bone.name));
            }
            bone.ClearErrors();
        });
        m_isReferencePoseDirty = true;
    }

    SR_HTYPES_NS::Ref<Bone>& Skeleton::GetRootBone() noexcept {
        if (auto&& pParent = m_parent.Get()) {
            return pParent->GetRootBone();
        }
        return m_rootBone;
    }

    const SR_GRAPH_NS::RenderContext::Ptr& Skeleton::GetRenderContext() const noexcept {
        if (!m_renderContext) SR_UNLIKELY_ATTRIBUTE {
            m_renderContext = (RenderContext*)SR_UTILS_NS::StoreUtils::Temp::GetPointer("RenderContext");
            SRAssert2(m_renderContext, "Failed to get render context from thread context!");
        }
        return m_renderContext;
    }

    const Pipeline::Ptr& Skeleton::GetPipeline() const noexcept {
        if (m_pipeline) SR_LIKELY_ATTRIBUTE {
            return m_pipeline;
        }

        SR_TRACY_ZONE;

        m_pipeline = GetRenderContext()->GetPipeline();
        SRAssert2(m_pipeline, "Skeleton::GetPipeline() : m_pipeline is nullptr!");

        return m_pipeline;
    }

    int32_t Skeleton::GetOffsetsSSBO() const noexcept {
        if (!m_offsetsSSBO || m_isOffsetsSSBODirty) {
            SR_TRACY_ZONE;
            auto&& offsets = GetOffsets();
            m_offsetsSSBO = SR_GRAPH_NS::SSBOInstance::Create<SR_MATH_NS::Matrix4x4>(offsets.size(), SSBOUsage::CPUToGPU);
            m_offsetsSSBO->UpdateSSBO(offsets.data());
            m_isOffsetsSSBODirty = false;
        }
        return m_offsetsSSBO->GetSSBO();
    }

    int32_t Skeleton::GetBonesSSBO() const noexcept {
        SR_TRACY_ZONE;

        const auto frame = m_multiFrameSSBOResources ? GetPipeline()->GetCurrentImageIndex() : 0;
        if (!m_bonesSSBO[frame] || m_isBonesSSBODirty) {
            m_isBonesSSBODirty = false;
            auto&& matrices = const_cast<Skeleton*>(this)->GetMatrices();
            if (!matrices.empty()) {
                m_bonesSSBO[frame] = SR_GRAPH_NS::SSBOInstance::Create<SR_MATH_NS::Matrix4x4>(matrices.size(), SSBOUsage::CPUToGPU);
            }
            else {
                SR_ERROR("Skeleton::GetBonesSSBO() : matrices are empty!");
                return SR_ID_INVALID;
            }
        }

        return m_bonesSSBO[frame]->GetSSBO();
    }

    bool Skeleton::TryInitializeBonesFromMesh() {
        SR_TRACY_ZONE;

        SR_HTYPES_NS::RawMesh::Ptr pRawMesh = GetSkeletonRawMesh().GetRawMesh();

        if (pRawMesh) {
        #ifdef SR_UTILS_ASSIMP
            const aiScene* pScene = static_cast<const aiScene*>(pRawMesh->GetAssimpScene());

            if (!pScene || !pScene->mRootNode) {
                return false;
            }

            const SR_HTYPES_NS::Function<void(aiNode*, SR_ANIMATIONS_NS::Bone*)> processNode = [&](aiNode* node, SR_ANIMATIONS_NS::Bone* pBone) {
                if (SR_UTILS_NS::StringView(node->mName.C_Str(), node->mName.length).find("_$AssimpFbx$_") != SR_UTILS_NS::StringView::npos) {
                    for (uint32_t i = 0; i < node->mNumChildren; ++i) {
                        processNode(node->mChildren[i], pBone);
                    }
                    return;
                }
                pBone = AddBone(pBone, node->mName.C_Str(), false);

                for (uint32_t i = 0; i < node->mNumChildren; ++i) {
                    processNode(node->mChildren[i], pBone);
                }
            };

            processNode(pScene->mRootNode, m_rootBone.Get());
        #endif

            return m_rootBone;
        }

        return false;
    }

    const SkeletonRig* Skeleton::GetRig() const noexcept {
        return m_rig.GetResource().Get();
    }

    const SR_HTYPES_NS::RawMeshHolder& Skeleton::GetSkeletonRawMesh() const {
        if (!m_rig.IsValid()) {
            return m_skeleton;
        }
        return m_rig.GetResource()->GetSkeleton();
    }

    void Skeleton::SetRig(const SR_UTILS_NS::ResourceRef<SkeletonRig>& rig) {
        m_rig = rig;
        OnRawMeshChanged();
        ReInitMeshSubscription();
    }

    void Skeleton::SetRawMesh(const SR_HTYPES_NS::RawMeshHolder& rawMesh) {
        m_skeleton = rawMesh;
        OnRawMeshChanged();
        ReInitMeshSubscription();
    }

    void Skeleton::ForEachTransform(const SR_HTYPES_NS::Function<void(SR_UTILS_NS::Transform&)>& callback) {
        SR_TRACY_ZONE;
        if (m_isNeedRecalcTransforms) {
            CalculateTransforms();
        }
        for (auto&& pTransform : m_transforms) {
            if (pTransform) {
                callback(*pTransform);
            }
        }
    }

    void Skeleton::ForEachBone(const SR_UTILS_NS::Function<void(Bone&)>& callback) {
        SR_TRACY_ZONE;

        if (auto&& pParent = m_parent.Get()) {
            pParent->ForEachBone(callback);
        }
        else if (GetRootBone()) {
            const SR_HTYPES_NS::Function<void(SR_ANIMATIONS_NS::Bone*)> processBone = [&](SR_ANIMATIONS_NS::Bone* pBone) {
                callback(*pBone);
                for (auto&& pSubBone : pBone->bones) {
                    processBone(pSubBone.Get());
                }
            };

            processBone(GetRootBone().Get());
        }
    }

    void Skeleton::ReInitMeshSubscription() {
        m_onRawMeshReloaded.Reset();
        if (auto&& pSkeleton = GetSkeletonRawMesh().GetRawMesh()) {
            m_onRawMeshReloaded = pSkeleton->Subscribe(SR_UTILS_NS::IResource::RELOAD_DONE_EVENT, [this](const SR_UTILS_NS::SubscriptionMessage& msg) {
                OnRawMeshChanged();
            });
        }
    }
}
