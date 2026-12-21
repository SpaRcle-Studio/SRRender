//
// Created by Monika on 22.05.2023.
//

#include <Graphics/Types/IRenderComponent.h>
#include <Graphics/Render/RenderScene.h>
#include <Graphics/Render/RenderStrategy.h>
#include <Graphics/Material/Material.h>
#include <Graphics/Types/Shader.h>
#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Memory/DescriptorManager.h>

#include <Utils/World/Scene.h>
#include <Utils/ECS/GameObject.h>
#include <Utils/ECS/TransformRect.h>

#include <Codegen/IRenderComponent.generated.hpp>

namespace SR_GTYPES_NS {
    IRenderComponentInternalData::IRenderComponentInternalData(const IRenderComponentInternalData& other)
        : aabb(other.aabb)
        , vertexLayoutDescription(other.vertexLayoutDescription)
        , materialRegisterId(other.materialRegisterId)
        , renderQueues(other.renderQueues)
    { }

    IRenderComponentInternalData& IRenderComponentInternalData::operator=(const IRenderComponentInternalData& other) {
        if (this != &other) {
            aabb = other.aabb;
            vertexLayoutDescription = other.vertexLayoutDescription;
            materialRegisterId = other.materialRegisterId;
            renderQueues = other.renderQueues;
        }
        return *this;
    }

    IRenderComponentInternalData::~IRenderComponentInternalData() {
        delete pMotionHistory;
    }

    IRenderComponent::~IRenderComponent() {
        SRAssert(!m_registrationInfo.has_value());
        SRAssert2(!m_isWaitReRegister, "Application may will crash if you delete mesh with waiting re-register!");
    }

    void IRenderComponent::OnEnable() {
        if (!IsRenderObjectRegistered()) {
            ReRegisterRenderObject();
        }
        MarkUniformsDirty();
        Super::OnEnable();
    }

    void IRenderComponent::OnDisable() {
        UnRegisterRenderObject();
        Super::OnDisable();
    }

    IRenderComponent::CameraPtr IRenderComponent::GetCamera() const {
        if (auto&& pRenderScene = TryGetRenderScene()) {
            return pRenderScene->GetMainCamera();
        }
        return CameraPtr();
    }

    RenderScene* IRenderComponent::TryGetRenderScene() const {
        if (m_renderScene) {
            return m_renderScene;
        }

        auto&& pScene = TryGetScene();
        if (!pScene) {
            return m_renderScene;
        }

        m_renderScene = dynamic_cast<RenderScene*>(pScene->GetModule("Render"));

        return m_renderScene;
    }

    RenderScene* IRenderComponent::GetRenderScene() const {
        if (auto&& pRenderScene = TryGetRenderScene()) {
            return pRenderScene;
        }
        SRHalt("Invalid render scene!");
        return nullptr;
    }

    SR_UTILS_NS::Optional<int32_t> IRenderComponent::GetIBO() const {
        return SR_UTILS_NS::NullOpt;
    }

    SR_UTILS_NS::Optional<int32_t> IRenderComponent::GetVBO() const {
        return {};
    }

    void IRenderComponent::SetRegistrationInfo(const SR_UTILS_NS::Optional<RenderObjectRegistrationInfoInternal>& info) {
        m_registrationInfo = info;
    }

    void IRenderComponent::OnMatrixDirty() {
        MarkUniformsDirty();
        MarkCullingDirty();

        if (m_internalData && m_internalData->pMotionHistory && !m_internalData->pMotionHistory->isQueued) {
            if (auto&& pRenderScene = TryGetRenderScene(); pRenderScene && pRenderScene->IsMotionVectorsEnabled()) {
                m_internalData->pMotionHistory->isQueued = true;
                pRenderScene->QueueMotionHistory(this);
            }
        }

        Super::OnMatrixDirty();
    }

    void IRenderComponent::OnDestroy() {
        m_isDestroyingState = true;

        if (m_internalData && m_internalData->pMotionHistory && m_internalData->pMotionHistory->isQueued) {
            if (auto&& pRenderScene = TryGetRenderScene()) {
                pRenderScene->RemoveMotionHistory(this);
            }
            m_internalData->pMotionHistory->isQueued = false;
        }

        if (IsRenderObjectRegistered()) {
            GetRenderScene()->Remove(this);
        }

        FreeVideoMemory();
        SetMaterial(SR_HTYPES_NS::Ref<SR_GRAPH_NS::BaseMaterial>());

        Super::OnDestroy();
    }

    RenderObjectRegistrationInfo IRenderComponent::CreateRegistrationInfo() const {
        SR_TRACY_ZONE;

        RenderObjectRegistrationInfo info = { };
        info.pObject = const_cast<IRenderComponent*>(this);
        info.internal.pMaterial = const_cast<BaseMaterial*>(GetMaterial().Get());
        if (const auto vbo = GetVBO()) {
            info.internal.VBO = vbo.value();
        }
        info.internal.castShadows = IsCastShadows();
        info.internal.colorBuffer = IsUseColorBuffer();

        if (auto&& pSO = GetSceneObject()) {
            info.internal.layer = pSO->GetLayer();
        }

        if (auto&& pRectTransform = GetTransformAs<SR_UTILS_NS::TransformRect>()) {
            info.internal.priority = pRectTransform->GetPriority();
        }
        else {
            info.internal.priority = GetRenderPriority();
        }

        return info;
    }

    void IRenderComponent::OnLayerChanged() {
        ReRegisterRenderObject();
        Super::OnLayerChanged();
    }

    void IRenderComponent::OnPriorityChanged() {
        ReRegisterRenderObject();
        Super::OnPriorityChanged();
    }

    bool IRenderComponent::IsRenderObjectRegistered() const noexcept {
        return m_registrationInfo.has_value();
    }

    const RenderObjectRegistrationInfoInternal& IRenderComponent::GetRegistrationInfo() const noexcept {
        return m_registrationInfo.value();
    }

    void IRenderComponent::OnReRegistered() {
        m_isWaitReRegister = false;
    }

    void IRenderComponent::UnRegisterRenderObject() {
        if (IsRenderObjectRegistered()) {
            GetRenderScene()->Remove(this);
        }
    }

    void IRenderComponent::ReRegisterRenderObject() {
        SR_TRACY_ZONE;

        if (!IsActive()) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        if (m_isDestroyingState) {
            return;
        }

        auto&& pRenderScene = TryGetRenderScene();
        if (IsRenderObjectRegistered()) {
            if (m_isWaitReRegister) {
                return;
            }

            m_isWaitReRegister = true;

            RenderObjectRegistrationInfo info;
            info.internal = m_registrationInfo.value();
            info.pObject = this;
            pRenderScene->ReRegister(info);
        }
        else if (pRenderScene && IsRegistrationAllowed()) {
            pRenderScene->Register(this);
        }
    }

    const SR_MATH_NS::AABB& IRenderComponent::GetAABB() const {
        auto&& internalData = GetInternalData();
        if (m_isAABBDirty) SR_UNLIKELY_ATTRIBUTE {
            if (auto&& pTransform = GetTransform()) {
                auto&& pCustomBounds = GetCustomBounds();
                internalData.aabb = pTransform->GetMatrix().TransformAABB(pCustomBounds ? *pCustomBounds : m_aabb);
                m_isAABBDirty = false;
            }
        }
        return internalData.aabb;
    }

    void IRenderComponent::UseSamplers(SR_GTYPES_NS::Shader& shader) {
        SR_TRACY_ZONE;
        m_material->UseSamplers(shader);
    }

    void IRenderComponent::MarkMaterialDirty() {
        m_dirtyMaterial = true;
    }

    void IRenderComponent::SetMaterial(const SR_UTILS_NS::Path& path) {
        SR_TRACY_ZONE;
        SetMaterial(Material::Load(path));
    }

    void IRenderComponent::SetMaterial(const SR_HTYPES_NS::Ref<SR_GRAPH_NS::BaseMaterial>& pRawMaterial) {
        SR_TRACY_ZONE;

        /// Сцены и префабы старого формата приходят сюда при загрузке
        auto&& pMaterial = Material::FromLegacy(pRawMaterial);

        if (pMaterial == m_material) {
            return;
        }

        MarkMaterialDirty();
        m_hasErrors = false;

        auto&& internalData = GetInternalData();
        if (m_material) {
            m_material->Unregister(&internalData.materialRegisterId);
        }

        m_material = pMaterial;

        if (m_material) {
            internalData.materialRegisterId = m_material->Register(this);
        }

        if (IsRenderObjectRegistered()) {
            ReRegisterRenderObject();
        }
    }

    void IRenderComponent::UseMaterial(SR_GTYPES_NS::Shader& shader) {
        m_material->Use(shader);
    }

    void IRenderComponent::UseMotionUniforms(SR_GTYPES_NS::Shader& shader) {
        auto&& pRenderScene = TryGetRenderScene();
        if (!pRenderScene || !pRenderScene->IsMotionVectorsEnabled()) SR_LIKELY_ATTRIBUTE {
            return;
        }

        auto&& pTransform = GetTransform();
        if (!pTransform) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        auto&& internalData = GetInternalData();
        if (!internalData.pMotionHistory) {
            internalData.pMotionHistory = new RenderComponentMotionHistory();
            internalData.pMotionHistory->matrix = pTransform->GetMatrix();
            internalData.pMotionHistory->previousMatrix = internalData.pMotionHistory->matrix;
            internalData.pMotionHistory->frame = pRenderScene->GetFrameNumber();
        }

        /// Матрица не менялась с прошлого кадра - объект неподвижен
        auto&& history = *internalData.pMotionHistory;
        if (history.frame != pRenderScene->GetFrameNumber() && history.hasMotion) {
            history.previousMatrix = history.matrix;
            history.hasMotion = false;
        }

        shader.SetMat4(SHADER_PREVIOUS_MODEL_MATRIX, history.previousMatrix);
    }

    void IRenderComponent::UpdateMotionHistory(uint64_t frame) {
        auto&& internalData = GetInternalData();
        if (!internalData.pMotionHistory) {
            return;
        }

        auto&& history = *internalData.pMotionHistory;
        history.isQueued = false;

        auto&& pTransform = GetTransform();
        if (!pTransform || history.frame == frame) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        history.previousMatrix = history.matrix;
        history.matrix = pTransform->GetMatrix();
        history.frame = frame;
        history.hasMotion = std::memcmp(&history.previousMatrix, &history.matrix, sizeof(SR_MATH_NS::Matrix4x4)) != 0;
    }

    bool IRenderComponent::HasMotion() const noexcept {
        auto&& internalData = GetInternalData();
        return internalData.pMotionHistory && internalData.pMotionHistory->hasMotion;
    }

    void IRenderComponent::MarkUniformsDirty() {
        SR_TRACY_ZONE;

        if (!IsActive()) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        for (auto&& link : GetRenderQueues()) {
            link.pQueue->MarkObjectDirty(link.objectIndex);
        }
    }

    void IRenderComponent::MarkCullingDirty() {
        m_isAABBDirty = true;

        if (!IsRenderObjectRegistered()) {
            return;
        }

        if (auto&& pRenderScene = TryGetRenderScene()) {
            if (auto&& pRenderStrategy = pRenderScene->GetRenderStrategy()) {
                pRenderStrategy->MarkCullingDirty(m_registrationInfo->poolId);
            }
        }
    }

    SR_UTILS_NS::Vector<RenderQueueLink>& IRenderComponent::GetRenderQueues() noexcept {
        return GetInternalData().renderQueues;
    }

    void IRenderComponent::SetCastShadows(bool castShadows) {
        if (m_castShadows == castShadows) {
            return;
        }
        m_castShadows = castShadows;
        if (IsRenderObjectRegistered()) {
            ReRegisterRenderObject();
        }
    }

    void IRenderComponent::SetUseColorBuffer(bool useColorBuffer) {
        if (m_useColorBuffer == useColorBuffer) {
            return;
        }
        m_useColorBuffer = useColorBuffer;
        if (IsRenderObjectRegistered()) {
            ReRegisterRenderObject();
        }
    }

    void IRenderComponent::SetAABB(const SR_MATH_NS::AABB& aabb) {
        if (m_aabb == aabb) {
            return;
        }
        m_aabb = aabb;
        MarkCullingDirty();
    }

    IRenderComponentInternalData& IRenderComponent::GetInternalData() const {
        if (!m_internalData) {
            m_internalData = new IRenderComponentInternalData();
        }
        return *m_internalData;
    }

    void IRenderComponent::SetVertexLayoutDescription(const SR_UTILS_NS::VertexLayoutDescription& description) {
        GetInternalData().vertexLayoutDescription = description;
    }

    const SR_UTILS_NS::VertexLayoutDescription& IRenderComponent::GetVertexLayoutDescription() const noexcept {
        return GetInternalData().vertexLayoutDescription;
    }

    Pipeline* IRenderComponent::GetPipeline() const noexcept {
        return const_cast<Pipeline*>(GetRenderScene()->GetPipelineRef().Get());
    }

    Pipeline* IRenderComponent::TryGetPipeline() const noexcept {
        if (auto&& pRenderScene = TryGetRenderScene()) {
            return const_cast<Pipeline*>(pRenderScene->GetPipelineRef().Get());
        }
        return nullptr;
    }

    SR_UTILS_NS::VertexLayoutDescriptionsRef IRenderComponent::GetShaderVertexLayoutDescriptions() const noexcept {
        return SR_UTILS_NS::VertexLayoutDescriptionsRef();
    }

    const SR_UTILS_NS::UI::MaskInfo& IRenderComponent::GetMaskInfo() const {
        static SR_UTILS_NS::UI::MaskInfo emptyMaskInfo;
        return emptyMaskInfo;
    }

    void IRenderComponent::SetAABBDirty() {
        MarkCullingDirty();
    }

    /// ================================================================================================================

    UIRenderComponent::~UIRenderComponent() {
        SRAssert(m_virtualUBO == SR_ID_INVALID);
        SRAssert(m_virtualDescriptor == SR_ID_INVALID);
    }

    void UIRenderComponent::SetSubtreeOpacity(float_t opacity) {
        SR_TRACY_ZONE;
        if (auto&& pObject = GetSceneObject()) {
            ApplySubtreeOpacity(*pObject, SR_CLAMP(opacity, 0.f, 1.f));
        }
    }

    void UIRenderComponent::ApplySubtreeOpacity(SR_UTILS_NS::SceneObject& object, float_t opacity) {
        for (auto&& pComponent : object.GetComponents()) {
            if (auto&& pUI = const_cast<UIRenderComponent*>(dynamic_cast<const UIRenderComponent*>(pComponent.Get())); pUI && pUI->m_opacity != opacity) {
                pUI->m_opacity = opacity;
                pUI->MarkUniformsDirty();
            }
        }
        for (auto&& pChild : object.GetChildrenRef()) {
            ApplySubtreeOpacity(*pChild, opacity);
        }
    }

    void UIRenderComponent::UseModelMatrix(Shader& shader) {
        IRenderComponent::UseModelMatrix(shader);
        static const SR_UTILS_NS::StringAtom opacityId = "uiOpacity";
        shader.SetFloat(opacityId, m_opacity);
    }

    void UIRenderComponent::OnMaskDirty() {
        Super::OnMaskDirty();
        m_isMaskDirty = true;
    }

    const SR_UTILS_NS::UI::MaskInfo& UIRenderComponent::GetMaskInfo() const {
        if (m_isMaskDirty) {
            if (auto&& pTransform = GetTransformAs<SR_UTILS_NS::TransformRect>()) {
                m_maskInfo = pTransform->GetMaskInfo();
                m_isMaskDirty = false;
            }
        }
        return m_maskInfo;
    }

    bool UIRenderComponent::IsActive() const noexcept {
        return Super::IsActive() && !m_hasErrors;
    }

    void UIRenderComponent::FreeVideoMemory() {
        if (auto&& pPipeline = TryGetPipeline()) {
            pPipeline->GetUBOManager().TryFreeUBO(&m_virtualUBO);
            pPipeline->GetDescriptorManager().TryFreeDescriptorSet(&m_virtualDescriptor);
        }
        Super::FreeVideoMemory();
    }
}
