//
// Created by Monika on 23.11.2023.
//

#include <Graphics/Material/Material.h>
#include <Graphics/UI/Gizmo.h>
#include <Graphics/Types/Camera.h>
#include <Graphics/Types/Mesh.h>
#include <Graphics/Render/RenderTechnique.h>
#include <Graphics/Render/RenderScene.h>

#include <Utils/ECS/Transform3D.h>
#include <Utils/Input/InputSystem.h>
#include <Utils/DebugDraw.h>
#include <Utils/World/Scene.h>

#include <Enum/Axis.hpp>

#include <Codegen/Gizmo.generated.hpp>

namespace SR_GRAPH_UI_NS {
    void Gizmo::OnAttached() {
        Super::OnAttached();
    }

    void Gizmo::OnDestroy() {
        ReleaseGizmo();
        Super::OnDestroy();
    }

    void Gizmo::LoadMesh(GizmoOperation operation, SR_UTILS_NS::StringAtom path, SR_UTILS_NS::StringAtom name, GizmoMeshLoadMode mode) { /// NOLINT
        SR_TRACY_ZONE;

        if (!SR_MATH_NS::IsMaskIncludedSubMask(m_operation, operation)) {
            return;
        }

        if (mode == GizmoMeshLoadMode::All) {
            LoadMesh(operation, path, name, GizmoMeshLoadMode::Visual);
            LoadMesh(operation, path, name, GizmoMeshLoadMode::Selection);
            return;
        }

        if (!GetGameObject()) {
            return;
        }

        auto&& pMesh = SR_GTYPES_NS::Mesh::Load(path, name);
        if (!pMesh) {
            SR_ERROR("Gizmo::LoadMesh() : failed to load mesh!\n\tPath: {}\n\tName: {}", path, name);
            return;
        }

        pMesh->SetFrustumCullingType(FrustumCullingType::None);

        /////////////////////////////////////////////////////////////////////////////////pMeshComponent->AddSerializationFlags(SR_UTILS_NS::ObjectSerializationFlags::DontSave);

        const BaseMaterial::Ptr pMaterial = SR_GRAPH_NS::Material::CreateEmbedded();
        if (!pMaterial) {
            SR_ERROR("Gizmo::LoadMesh() : failed to create material!");
            return;
        }

        pMaterial->SetShader("Engine/Shaders/Gizmo/gizmo.srsl");
        pMaterial->SetColor("color", GetColorByOperation(operation));

        pMesh->SetMaterial(pMaterial);

        if (mode == GizmoMeshLoadMode::Visual) {
            if (SR_MATH_NS::IsMaskIncludedSubMask(operation, GizmoOperation::Rotate)) {
                auto&& gameObject = GetGameObjectByOperation(mode, operation);
                gameObject->AddComponent(pMesh.StaticCast<SR_UTILS_NS::Component>());
                gameObject->SetLayer("Gizmo");
            }
            else {
                GetGameObject()->AddComponent(pMesh.StaticCast<SR_UTILS_NS::Component>());
            }
            m_meshes[operation].pVisual = pMesh;
        }
        else if (mode == GizmoMeshLoadMode::Selection) {
            if (SR_MATH_NS::IsMaskIncludedSubMask(operation, GizmoOperation::Rotate)) {
                auto&& gameObject = GetGameObjectByOperation(mode, operation);
                gameObject->AddComponent(pMesh.StaticCast<SR_UTILS_NS::Component>());
                gameObject->SetLayer("GizmoSelection");
            }
            else {
                GetGameObject()->GetOrCreateChild("Selection")->AddComponent(pMesh.StaticCast<SR_UTILS_NS::Component>());
            }
            m_meshes[operation].pSelection = pMesh;
        }
        else {
            SRHalt("Unresolved situation!");
        }
    }

    void Gizmo::OnEnable() {
        m_isGizmoDirty = true;
        Super::OnEnable();
    }

    void Gizmo::LoadGizmo() {
        if (!m_isGizmoDirty) {
            return;
        }

        ReleaseGizmo();

        SRAssert(m_meshes.empty());

        GetGameObject()->SetLayer("Gizmo");
        GetGameObject()->GetOrCreateChild("Selection")->SetLayer("GizmoSelection");
        SR_MAYBE_UNUSED auto&& debugObject = GetGameObject()->GetOrCreateChild("Debug");

        if (IsBoundsMode()) {
            LoadBoundsMeshes();
            m_isGizmoDirty = false;
            return;
        }

        static const SR_UTILS_NS::StringAtom gizmoFile = "Engine/Models/gizmo-translation.fbx";

        LoadMesh(GizmoOperation::TranslateCenter, gizmoFile, "CenterTranslation", GizmoMeshLoadMode::Visual);
        LoadMesh(GizmoOperation::TranslateCenter, gizmoFile, "CenterTranslationSelection", GizmoMeshLoadMode::Selection);

        LoadMesh(GizmoOperation::TranslateAltX, gizmoFile, "PlaneX", GizmoMeshLoadMode::All);
        LoadMesh(GizmoOperation::TranslateAltY, gizmoFile, "PlaneY", GizmoMeshLoadMode::All);
        LoadMesh(GizmoOperation::TranslateAltZ, gizmoFile, "PlaneZ", GizmoMeshLoadMode::All);

        LoadMesh(GizmoOperation::TranslateX, gizmoFile, "ArrowX", GizmoMeshLoadMode::Visual);
        LoadMesh(GizmoOperation::TranslateY, gizmoFile, "ArrowY", GizmoMeshLoadMode::Visual);
        LoadMesh(GizmoOperation::TranslateZ, gizmoFile, "ArrowZ", GizmoMeshLoadMode::Visual);

        LoadMesh(GizmoOperation::TranslateX, gizmoFile, "ArrowXSelection", GizmoMeshLoadMode::Selection);
        LoadMesh(GizmoOperation::TranslateY, gizmoFile, "ArrowYSelection", GizmoMeshLoadMode::Selection);
        LoadMesh(GizmoOperation::TranslateZ, gizmoFile, "ArrowZSelection", GizmoMeshLoadMode::Selection);

        if (!SR_MATH_NS::IsMaskIncludedSubMask(m_operation, GizmoOperation::Rotate2D)) {
            LoadMesh(GizmoOperation::RotateX, gizmoFile, "RotateX", GizmoMeshLoadMode::All);
            LoadMesh(GizmoOperation::RotateY, gizmoFile, "RotateY", GizmoMeshLoadMode::All);
            LoadMesh(GizmoOperation::RotateZ, gizmoFile, "RotateZ", GizmoMeshLoadMode::All);

            LoadMesh(GizmoOperation::RotateCenter, gizmoFile, "RotateCenter", GizmoMeshLoadMode::All);
        }

        LoadMesh(GizmoOperation::Rotate2D, gizmoFile, "Rotate2D", GizmoMeshLoadMode::All);

        LoadMesh(GizmoOperation::ScaleCenter, gizmoFile, "CenterScale", GizmoMeshLoadMode::Visual);
        LoadMesh(GizmoOperation::ScaleCenter, gizmoFile, "CenterScaleSelection", GizmoMeshLoadMode::Selection);

        LoadMesh(GizmoOperation::ScaleX, gizmoFile, "ScaleX", GizmoMeshLoadMode::All);
        LoadMesh(GizmoOperation::ScaleY, gizmoFile, "ScaleY", GizmoMeshLoadMode::All);
        LoadMesh(GizmoOperation::ScaleZ, gizmoFile, "ScaleZ", GizmoMeshLoadMode::All);

        m_isGizmoDirty = false;
    }

    void Gizmo::ReleaseGizmo() {
        SR_TRACY_ZONE;

        m_hoveredOperation = GizmoOperation::None;
        m_activeOperation = GizmoOperation::None;

        for (auto&& [operation, info] : m_meshes) {
            if (info.pSelection) {
                info.pSelection->Detach();
            }
            if (info.pVisual) {
                info.pVisual->Detach();
            }
        }

        m_meshes.clear();

        for (auto&& pEdge : m_boundsEdges) {
            if (pEdge) {
                pEdge->Detach();
            }
        }
        m_boundsEdges.clear();

        m_destroyCache.clear();

        if (auto&& pGameObject = GetGameObject()) {
            for (auto&& pChild : pGameObject->GetChildrenRef()) {
                if (pChild->GetName() != "Debug") {
                    m_destroyCache.emplace_back(pChild);
                }
            }
            for (auto&& pChild : m_destroyCache) {
                pChild->Destroy();
            }
        }

        m_isGizmoDirty = true;
    }

    void Gizmo::OnDisable() {
        ReleaseGizmo();
        Super::OnDisable();
    }

    void Gizmo::Update(float_t dt) {
        SR_TRACY_ZONE;

        if (!IsGizmoAvailable()) {
            ReleaseGizmo();
            return;
        }

        PrepareGizmo();

        if (IsBoundsMode()) {
            SR_MATH_NS::AABB bounds;
            SR_MATH_NS::Matrix4x4 matrix;
            if (!GetBounds(bounds, matrix)) {
                ReleaseGizmo();
                return;
            }
        }

        LoadGizmo();

        auto&& pCamera = GetCamera();
        if (!pCamera) {
            return;
        }

        auto&& pTechnique = pCamera->GetRenderTechnique();
        if (!pTechnique) {
            return;
        }

        UpdateGizmoTransform();

        if (m_activeOperation != GizmoOperation::None && !SR_UTILS_NS::Input::Instance().GetMouse(SR_UTILS_NS::MouseCode::MouseLeft)) {
            EndGizmo();
            m_activeOperation = GizmoOperation::None;
        }

        auto&& mousePos = pCamera->GetMousePos();
        if (mousePos.x < 0.f || mousePos.y < 0.f || mousePos.x > 1.f || mousePos.y > 1.f) {
            m_inputAccumulator.Accumulate();
            return;
        }

        if (!m_lastMousePos.IsFinite()) {
            m_lastMousePos = mousePos;
        }

        if (IsLocal()) {
            m_modelMatrix = m_modelMatrix.OrthogonalNormalize(); /// normalized for local scape
        }

        static const SR_UTILS_NS::StringAtom useOrthogonalDefine = "USE_ORTHOGONAL";

        m_hoveredOperation = GizmoOperation::None;

        for (auto&& [flag, info]: m_meshes) {
            if (info.pVisual) {
                if (IsGizmo2DSpace()) {
                    info.pVisual->GetMaterial()->GetMaterialData()->AddShaderDefine(useOrthogonalDefine);
                }
                else {
                    info.pVisual->GetMaterial()->GetMaterialData()->RemoveShaderDefine(useOrthogonalDefine);
                }
            }

            if (info.pSelection) {
                if (IsGizmo2DSpace()) {
                    info.pSelection->GetMaterial()->GetMaterialData()->AddShaderDefine(useOrthogonalDefine);
                }
                else {
                    info.pSelection->GetMaterial()->GetMaterialData()->RemoveShaderDefine(useOrthogonalDefine);
                }
            }
        }

        if (m_activeOperation == GizmoOperation::None) {
            auto&& pColorBufferPass = pTechnique->FindPassAs<SR_GRAPH_NS::ColorBufferPass>();
            if (m_colorRequest) {
                if (m_colorRequest->IsReady()) {
                    auto&& pMesh = m_colorRequest->GetMesh(false);
                    for (auto&& [flag, info] : m_meshes) {
                        if (!info.pVisual) {
                            continue;
                        }

                        if (pMesh == info.pSelection.Get() && info.pSelection.Get()) {
                            info.pVisual->GetMaterial()->SetColor("color", SR_UTILS_NS::Input::Instance().IsCursorLocked() ? GetColorByOperation(flag) : SR_MATH_NS::FColor(1.f, 1.f, 0.f, 1.f));
                            /// A locked cursor stays at the viewport center, so this hover can be a false positive.
                            m_hoveredOperation = flag;
                        }
                        else {
                            info.pVisual->GetMaterial()->SetColor("color", GetColorByOperation(flag));
                        }
                    }

                    if (!m_colorRequest->ChangeRequest(mousePos)) {
                        m_colorRequest = nullptr;
                    }
                }
                else {
                    m_inputAccumulator.Accumulate();
                    return;
                }
            }
            else if (pColorBufferPass) {
                m_colorRequest = pColorBufferPass->CreateColorRequest(mousePos);
            }
        }

        if (!m_inputAccumulator.IsEmpty()) {
            m_inputAccumulator.Apply(1);
        }

        if (SR_UTILS_NS::Input::Instance().GetMouseDown(SR_UTILS_NS::MouseCode::MouseLeft) && !SR_UTILS_NS::Input::Instance().IsCursorLocked()) {
            if (m_hoveredOperation != GizmoOperation::None && IsBoundsMode()) {
                m_activeOperation = m_hoveredOperation;
                if (BeginBoundsDrag(mousePos)) {
                    BeginGizmo();
                }
                else {
                    m_activeOperation = GizmoOperation::None;
                }
            }
            else if (m_hoveredOperation != GizmoOperation::None) {
                m_activeOperation = m_hoveredOperation;

                auto&& translationNormal = SR_MATH_NS::CalcTranslationPlanNormal(
                    m_modelMatrix,
                    pCamera->GetCameraEye(),
                    pCamera->GetCameraDir(),
                    GetAxis()
                );
                m_translationPlan = SR_MATH_NS::BuildPlan(m_modelMatrix.v.position, translationNormal);

                if (SR_MATH_NS::IsMaskIncludedSubMask(m_activeOperation, GizmoOperation::Rotate)) {
                    auto&& rotationNormal = IsLocal() ? SR_MATH_NS::CalcRotationPlanNormal(
                        m_modelMatrix,
                        pCamera->GetCameraDir(),
                        GetAxis()
                    ) : SR_MATH_NS::CalcRotationPlanNormal(pCamera->GetCameraDir(), GetAxis());

                    m_rotationPlan = SR_MATH_NS::BuildPlan(m_modelMatrix.v.position, rotationNormal);
                }

                auto&& screenRay = pCamera->GetScreenRay(mousePos, IsGizmo2DSpace());

                const float_t screenFactor = pCamera->CalculateScreenFactor(m_modelMatrix, m_moveFactor, IsGizmo2DSpace());

                m_translationPlanOrigin = screenRay.IntersectPlane(m_translationPlan);
                m_relativeOrigin = (m_translationPlanOrigin - m_modelMatrix.v.position.XYZ()) * (1.f / screenFactor);

                m_rotationVectorSource = screenRay.RotationVector(m_rotationPlan, m_modelMatrix.v.position.XYZ());
                m_rotationAngleOrigin = screenRay.ComputeAngleOnPlan(m_rotationPlan, m_modelMatrix.v.position.XYZ(), m_rotationVectorSource);

                BeginGizmo();
            }
        }

        ProcessGizmo(mousePos);

        m_lastMousePos = mousePos;

        if (!m_inputAccumulator.IsEmpty()) {
            m_inputAccumulator.Reset();
        }

        Super::Update(dt);
    }

    void Gizmo::ProcessGizmo(const SR_MATH_NS::FPoint& mousePos) {
        if (m_activeOperation == GizmoOperation::None) {
            return;
        }

        if (IsBoundsMode()) {
            ProcessBounds(mousePos);
            return;
        }

        auto&& pCamera = GetCamera();
        auto&& screenRay = pCamera->GetScreenRay(mousePos, IsGizmo2DSpace());
        const float_t screenFactor = pCamera->CalculateScreenFactor(m_modelMatrix, m_moveFactor, IsGizmo2DSpace());

        auto&& newPos = screenRay.IntersectPlane(m_translationPlan);
        auto&& newOrigin = newPos - m_relativeOrigin * screenFactor;
        auto&& delta = newOrigin - m_modelMatrix.v.position.XYZ();
        SR_MATH_NS::FVector3 axisValue;

        if (!(m_activeOperation & GizmoOperation::Alternative) && !(m_activeOperation & GizmoOperation::Center)) {
            axisValue = m_modelMatrix.GetAxis(GetAxis()).XYZ();
            const float_t lengthOnAxis = axisValue.Dot(delta);
            delta = axisValue * lengthOnAxis;
        }

        if (m_activeOperation & GizmoOperation::Translate) {
            OnGizmoTranslated(delta);
            UpdateGizmoTransform();
        }

        if (m_activeOperation & GizmoOperation::Rotate) {
            const SR_MATH_NS::Unit rotationAngle = screenRay.ComputeAngleOnPlan(m_rotationPlan, m_modelMatrix.v.position.XYZ(), m_rotationVectorSource);
            const SR_MATH_NS::Unit deltaAngle = rotationAngle - m_rotationAngleOrigin;

            auto&& rotationAxisLocalSpace = m_modelMatrix.Inverse().TransformVector(m_rotationPlan.XYZ()).Normalize();

            m_rotationVectorSource = screenRay.RotationVector(m_rotationPlan, m_modelMatrix.v.position.XYZ());
            m_rotationAngleOrigin = screenRay.ComputeAngleOnPlan(m_rotationPlan, m_modelMatrix.v.position.XYZ(), m_rotationVectorSource);

            OnGizmoRotated(SR_MATH_NS::Quaternion::AngleAxis(SR_DEG(deltaAngle), rotationAxisLocalSpace.XYZ()));

            UpdateGizmoTransform();
        }

        if (m_activeOperation & GizmoOperation::Scale) {
            uint8_t axisIndex = SR_UINT8_MAX;

            if (m_activeOperation & GizmoOperation::X) {
                axisIndex = 0;
            }
            else if (m_activeOperation & GizmoOperation::Y) {
                axisIndex = 1;
            }
            else if (m_activeOperation & GizmoOperation::Z) {
                axisIndex = 2;
            }

            SR_MATH_NS::FVector3 scale = SR_MATH_NS::FVector3::One();

            if (axisIndex != SR_UINT8_MAX) {
                axisValue = IsLocal() ? axisValue : SR_MATH_NS::FVector3::AxisByIndex(axisIndex);
                auto&& baseVector = m_translationPlanOrigin - m_modelMatrix.v.position.XYZ();
                const float_t ratio = axisValue.Dot(baseVector + delta) / axisValue.Dot(baseVector);
                scale[axisIndex] = SR_MAX(ratio, SR_BIG_EPSILON);
            }
            else {
                const float_t scaleDelta = (mousePos.x - m_lastMousePos.x) + (mousePos.y - m_lastMousePos.y);
                scale = SR_MATH_NS::FVector3(SR_MAX(1.f + scaleDelta, SR_BIG_EPSILON));
            }

            OnGizmoScaled(scale);

            UpdateGizmoTransform();
        }

        m_translationPlanOrigin = screenRay.IntersectPlane(m_translationPlan);
        m_relativeOrigin = (m_translationPlanOrigin - m_modelMatrix.v.position.XYZ()) * (1.f / screenFactor);
    }

    SR_MATH_NS::Axis Gizmo::GetAxis() const {
        SR_MATH_NS::Axis axis = SR_MATH_NS::Axis::None;
        axis |= (m_activeOperation & GizmoOperation::X) ? SR_MATH_NS::Axis::X : SR_MATH_NS::Axis::None;
        axis |= (m_activeOperation & GizmoOperation::Y) ? SR_MATH_NS::Axis::Y : SR_MATH_NS::Axis::None;
        axis |= (m_activeOperation & GizmoOperation::Z) ? SR_MATH_NS::Axis::Z : SR_MATH_NS::Axis::None;
        axis |= (m_activeOperation & GizmoOperation::Center) ? SR_MATH_NS::Axis::XYZ : SR_MATH_NS::Axis::None;
        return axis;
    }

    SR_MATH_NS::FColor Gizmo::GetColorByOperation(GizmoOperation operation) const {
        if (operation & GizmoOperation::Bounds) {
            switch (GetBoundsAxisIndex(operation)) {
                case 0: return SR_MATH_NS::FVector4(1.f, 0.f, 0.f, 0.75f);
                case 1: return SR_MATH_NS::FVector4(0.f, 1.f, 0.f, 0.75f);
                default: return SR_MATH_NS::FVector4(0.f, 0.f, 1.f, 0.75f);
            }
        }

        if (operation & GizmoOperation::Center) {
            return SR_MATH_NS::FVector4(1.f, 1.f, 1.f, 0.75f);
        }

        if ((operation & GizmoOperation::X && !(operation & GizmoOperation::Alternative)) || (operation == GizmoOperation::TranslateAltX)) {
            return SR_MATH_NS::FVector4(1.f, 0.f, 0.f, 0.75f);
        }

        if ((operation & GizmoOperation::Y && !(operation & GizmoOperation::Alternative)) || (operation == GizmoOperation::TranslateAltY)) {
            return SR_MATH_NS::FVector4(0.f, 1.f, 0.f, 0.75f);
        }

        if ((operation & GizmoOperation::Z && !(operation & GizmoOperation::Alternative)) || (operation == GizmoOperation::TranslateAltZ)) {
            return SR_MATH_NS::FVector4(0.f, 0.f, 1.f, 0.75f);
        }

        SRHalt("Unknown operation!");
        return SR_MATH_NS::FVector4();
    }

    SR_MATH_NS::Matrix4x4 Gizmo::GetGizmoMatrix() const {
        return SR_MATH_NS::Matrix4x4(
            GetTransform()->GetTranslation(),
            GetTransform()->GetQuaternion()
            /// ignore the scale, because gizmo automatically changes its own scale
        );
    }

    void Gizmo::OnGizmoTranslated(const SR_MATH_NS::FVector3& delta) {
        GetTransform()->Translate(GetTransform()->GetMatrix().GetQuat().Inverse() * delta);
    }

    void Gizmo::OnGizmoRotated(const SR_MATH_NS::Quaternion& delta) {
        GetTransform()->Rotate(delta);
    }

    void Gizmo::UpdateGizmoTransform() {
        SR_TRACY_ZONE;

        if (IsBoundsMode()) {
            UpdateBoundsTransform();
            return;
        }

        m_modelMatrix = GetGizmoMatrix();
        auto&& pCamera = GetCamera();

        const bool isScaleOperation = m_activeOperation & GizmoOperation::Scale;

        m_modelMatrix = SR_MATH_NS::Matrix4x4(
                m_modelMatrix.GetTranslate(),
                IsLocal() ? m_modelMatrix.GetQuat() : SR_MATH_NS::Quaternion::Identity(),
                isScaleOperation ? m_modelMatrix.GetScale() : SR_MATH_NS::FVector3(1.f)
        );

        if (!m_modelMatrix.IsFinite()) {
            m_modelMatrix = SR_MATH_NS::Matrix4x4::Identity();
        }

        if (IsHandledAnotherObject()) {
            GetTransform()->SetTranslation(m_modelMatrix.GetTranslate());
            GetTransform()->SetRotation(m_modelMatrix.GetQuat());
        }

        if (m_zoomFactor > 0.f) {
            auto&& modelMatrix = SR_MATH_NS::Matrix4x4::FromTranslate(GetTransform()->GetTranslation());
            const float_t screenFactor = pCamera->CalculateScreenFactor(modelMatrix, m_zoomFactor, IsGizmo2DSpace());
            GetTransform()->SetScale(screenFactor);
        }

        for (auto&& [flag, info] : m_meshes) {
            if (!info.pVisual || !info.pSelection) {
                continue;
            }

            if (!SR_MATH_NS::IsMaskIncludedSubMask(flag, GizmoOperation::Rotate)) {
                continue;
            }

            if (SR_MATH_NS::IsMaskIncludedSubMask(flag, GizmoOperation::Rotate2D)) {
                continue;
            }

            auto&& direction = pCamera->GetPosition() - GetTransform()->GetTranslation();

            auto&& right = IsLocal() ? GetTransform()->Right() : SR_MATH_NS::FVector3::Right();
            auto&& up = IsLocal() ? GetTransform()->Up() : SR_MATH_NS::FVector3::Up();
            auto&& forward = IsLocal() ? GetTransform()->Forward() : SR_MATH_NS::FVector3::Forward();

            auto&& directionRight = direction.ProjectOnPlane(right);
            auto&& directionUp = direction.ProjectOnPlane(up);
            auto&& directionForward = direction.ProjectOnPlane(forward);

            SR_MATH_NS::Quaternion quaternion;

            if (flag & GizmoOperation::X) {
                auto&& axis = directionRight.Cross(up).Normalize();
                quaternion = SR_MATH_NS::Quaternion::LookAt(-directionRight, axis).RotateZ(90);
            }
            else if (flag & GizmoOperation::Y) {
                quaternion = SR_MATH_NS::Quaternion::LookAt(-directionUp, up);
            }
            else if (flag & GizmoOperation::Z) {
                auto&& axis = directionForward.Cross(up).Normalize();
                quaternion = SR_MATH_NS::Quaternion::LookAt(directionForward, axis).RotateY(90).RotateX(-90);
            }
            else if (flag & GizmoOperation::Center) {
                quaternion = SR_MATH_NS::Quaternion::LookAt(-direction, SR_MATH_NS::FVector3::One());
            }

            info.pVisual->GetTransform()->SetGlobalRotation(quaternion);
            info.pSelection->GetTransform()->SetGlobalRotation(quaternion);
        }
    }

    Utils::Component::GameObjectPtr Gizmo::GetGameObjectByOperation(GizmoMeshLoadMode mode, GizmoOperation operation) const {
        auto&& root = mode == GizmoMeshLoadMode::Visual ? GetGameObject() : GetGameObject()->GetOrCreateChild("Selection");

        if (operation & GizmoOperation::Center) {
            return root->GetOrCreateChild("RotateCenter");
        }
        else if (operation & GizmoOperation::X) {
            return root->GetOrCreateChild("RotateX");
        }
        else if (operation & GizmoOperation::Y) {
            return root->GetOrCreateChild("RotateY");
        }
        else if (operation & GizmoOperation::Z) {
            return root->GetOrCreateChild("RotateZ");
        }

        SR_ERROR("Gizmo::GetGameObjectByOperation() : unknown operation!");

        return nullptr;
    }

    void Gizmo::SetOperation(GizmoOperation operation) {
        if (m_operation == operation) {
            return;
        }

        m_operation = operation;
        m_isGizmoDirty = true;
    }

    void Gizmo::OnGizmoScaled(const SR_MATH_NS::FVector3& delta) {
        GetTransform()->Scale(delta);
    }

    SR_GTYPES_NS::Camera* Gizmo::GetCamera() const {
        auto&& pScene = TryGetScene();
        if (!pScene) {
            return nullptr;
        }

        if (auto&& pRenderScene = dynamic_cast<RenderScene*>(pScene->GetModule("Render"))) {
            return pRenderScene->GetMainCamera().Get();
        }
        return nullptr;
    }

    /// ================================================================================================================

    static constexpr std::array<GizmoOperation, 6> BOUNDS_HANDLES = {
        GizmoOperation::BoundsX, static_cast<GizmoOperation>(GizmoOperation::BoundsX | GizmoOperation::Alternative),
        GizmoOperation::BoundsY, static_cast<GizmoOperation>(GizmoOperation::BoundsY | GizmoOperation::Alternative),
        GizmoOperation::BoundsZ, static_cast<GizmoOperation>(GizmoOperation::BoundsZ | GizmoOperation::Alternative),
    };

    static constexpr uint8_t BOUNDS_EDGES_COUNT = 12;
    /// размеры в clip-space
    static constexpr float_t BOUNDS_HANDLE_SIZE = 0.012f;
    static constexpr float_t BOUNDS_EDGE_THICKNESS = 0.0015f;

    uint8_t Gizmo::GetBoundsAxisIndex(GizmoOperation operation) {
        if (operation & GizmoOperation::Y) {
            return 1;
        }
        if (operation & GizmoOperation::Z) {
            return 2;
        }
        return 0;
    }

    SR_HTYPES_NS::Ref<SR_GTYPES_NS::Mesh> Gizmo::CreateBoundsMesh(const GameObjectPtr& pGameObject, const SR_MATH_NS::FColor& color) {
        static const SR_UTILS_NS::Path cubePath = "Engine/Models/cube.obj";

        auto&& pMesh = SR_GTYPES_NS::Mesh::Load(cubePath, 0);
        if (!pMesh) {
            SR_ERROR("Gizmo::CreateBoundsMesh() : failed to load mesh!\n\tPath: {}", cubePath.ToStringRef());
            return nullptr;
        }

        pMesh->SetFrustumCullingType(FrustumCullingType::None);

        const BaseMaterial::Ptr pMaterial = SR_GRAPH_NS::Material::CreateEmbedded();
        if (!pMaterial) {
            SR_ERROR("Gizmo::CreateBoundsMesh() : failed to create material!");
            return nullptr;
        }

        pMaterial->SetShader("Engine/Shaders/Gizmo/gizmo.srsl");
        pMaterial->SetColor("color", color);
        pMesh->SetMaterial(pMaterial);

        pGameObject->AddComponent(pMesh.StaticCast<SR_UTILS_NS::Component>());

        return pMesh;
    }

    void Gizmo::LoadBoundsMeshes() {
        SR_TRACY_ZONE;

        auto&& pRoot = GetGameObject();
        auto&& pSelectionRoot = pRoot->GetOrCreateChild("Selection");

        for (uint8_t i = 0; i < BOUNDS_HANDLES.size(); ++i) {
            const GizmoOperation operation = BOUNDS_HANDLES[i];

            SR_UTILS_NS::FormatTo(m_boundsNameBuffer, "BoundsHandle{}", i);
            const SR_UTILS_NS::StringAtom name = m_boundsNameBuffer;

            auto&& pVisualObject = pRoot->GetOrCreateChild(name);
            pVisualObject->SetLayer("Gizmo");

            auto&& pSelectionObject = pSelectionRoot->GetOrCreateChild(name);
            pSelectionObject->SetLayer("GizmoSelection");

            auto&& info = m_meshes[operation];
            info.pVisual = CreateBoundsMesh(pVisualObject, GetColorByOperation(operation));
            info.pSelection = CreateBoundsMesh(pSelectionObject, GetColorByOperation(operation));
        }

        static const SR_MATH_NS::FColor edgeColor = SR_MATH_NS::FColor(1.f, 1.f, 1.f, 0.75f);

        for (uint8_t i = 0; i < BOUNDS_EDGES_COUNT; ++i) {
            SR_UTILS_NS::FormatTo(m_boundsNameBuffer, "BoundsEdge{}", i);
            auto&& pEdgeObject = pRoot->GetOrCreateChild(SR_UTILS_NS::StringAtom(m_boundsNameBuffer));
            pEdgeObject->SetLayer("Gizmo");
            m_boundsEdges.emplace_back(CreateBoundsMesh(pEdgeObject, edgeColor));
        }

        UpdateBoundsTransform();
    }

    void Gizmo::UpdateBoundsTransform() {
        SR_TRACY_ZONE;

        SR_MATH_NS::AABB bounds;
        SR_MATH_NS::Matrix4x4 matrix;
        if (!GetBounds(bounds, matrix)) {
            return;
        }

        auto&& pCamera = GetCamera();
        if (!pCamera) {
            return;
        }

        /// корень gizmo без масштаба, масштаб объекта переносим на позиции и размеры дочерних мешей
        const SR_MATH_NS::FVector3 scale = matrix.GetScale();

        GetTransform()->SetTranslation(matrix.GetTranslate());
        GetTransform()->SetRotation(matrix.GetQuat());
        GetTransform()->SetScale(SR_MATH_NS::FVector3::One());

        const SR_MATH_NS::FVector3 center = bounds.GetCenter();

        for (auto&& [operation, info] : m_meshes) {
            if (!(operation & GizmoOperation::Bounds)) {
                continue;
            }

            const uint8_t axis = GetBoundsAxisIndex(operation);

            SR_MATH_NS::FVector3 point = center;
            point[axis] = (operation & GizmoOperation::Alternative) ? bounds.min[axis] : bounds.max[axis];

            const auto worldMatrix = SR_MATH_NS::Matrix4x4::FromTranslate(matrix.TransformPoint(point).XYZ());
            const float_t size = pCamera->CalculateScreenFactor(worldMatrix, BOUNDS_HANDLE_SIZE, false);

            for (auto&& pMesh : std::array{ info.pVisual.Get(), info.pSelection.Get() }) {
                if (pMesh) {
                    pMesh->GetTransform()->SetTranslation(point * scale);
                    pMesh->GetTransform()->SetScale(SR_MATH_NS::FVector3(size));
                }
            }
        }

        if (m_boundsEdges.size() != BOUNDS_EDGES_COUNT) {
            return;
        }

        const auto centerMatrix = SR_MATH_NS::Matrix4x4::FromTranslate(matrix.TransformPoint(center).XYZ());
        const float_t thickness = pCamera->CalculateScreenFactor(centerMatrix, BOUNDS_EDGE_THICKNESS, false);

        const SR_MATH_NS::FVector3 halfSize = bounds.GetExtends() * scale;

        uint8_t edgeIndex = 0;
        for (uint8_t axis = 0; axis < 3; ++axis) {
            const uint8_t axisB = (axis + 1) % 3;
            const uint8_t axisC = (axis + 2) % 3;

            for (uint8_t corner = 0; corner < 4; ++corner) {
                SR_MATH_NS::FVector3 point = center;
                point[axisB] = (corner & 1) ? bounds.max[axisB] : bounds.min[axisB];
                point[axisC] = (corner & 2) ? bounds.max[axisC] : bounds.min[axisC];

                SR_MATH_NS::FVector3 edgeScale = SR_MATH_NS::FVector3(thickness);
                edgeScale[axis] = SR_MAX(halfSize[axis], thickness);

                if (auto&& pEdge = m_boundsEdges[edgeIndex]) {
                    pEdge->GetTransform()->SetTranslation(point * scale);
                    pEdge->GetTransform()->SetScale(edgeScale);
                }

                ++edgeIndex;
            }
        }
    }

    bool Gizmo::BeginBoundsDrag(const SR_MATH_NS::FPoint& mousePos) {
        auto&& pCamera = GetCamera();
        if (!pCamera) {
            return false;
        }

        SR_MATH_NS::Matrix4x4 matrix;
        if (!GetBounds(m_boundsDragStart, matrix)) {
            return false;
        }

        const uint8_t axis = GetBoundsAxisIndex(m_activeOperation);

        SR_MATH_NS::FVector3 point = m_boundsDragStart.GetCenter();
        point[axis] = (m_activeOperation & GizmoOperation::Alternative) ? m_boundsDragStart.min[axis] : m_boundsDragStart.max[axis];

        const SR_MATH_NS::FVector3 worldPoint = matrix.TransformPoint(point).XYZ();
        const SR_MATH_NS::FVector3 axisDir = matrix.TransformVector(SR_MATH_NS::FVector3::AxisByIndex(axis)).XYZ();

        m_boundsAxisLength = axisDir.Length();
        if (m_boundsAxisLength <= SR_FLT_EPSILON) {
            return false;
        }

        m_boundsAxisDir = axisDir / m_boundsAxisLength;

        /// плоскость, содержащая ось и максимально повернутая к камере
        const SR_MATH_NS::FVector3 toCamera = worldPoint - pCamera->GetCameraEye();
        const SR_MATH_NS::FVector3 normal = m_boundsAxisDir.Cross(toCamera).Cross(m_boundsAxisDir);
        if (normal.Length() <= SR_FLT_EPSILON) {
            return false;
        }

        m_boundsDragPlane = SR_MATH_NS::BuildPlan(worldPoint, normal.Normalize());
        m_boundsDragOrigin = pCamera->GetScreenRay(mousePos, false).IntersectPlane(m_boundsDragPlane);

        return true;
    }

    void Gizmo::ProcessBounds(const SR_MATH_NS::FPoint& mousePos) {
        auto&& pCamera = GetCamera();
        if (!pCamera) {
            return;
        }

        const SR_MATH_NS::FVector3 hit = pCamera->GetScreenRay(mousePos, false).IntersectPlane(m_boundsDragPlane);
        const float_t distance = (hit - m_boundsDragOrigin).Dot(m_boundsAxisDir) / m_boundsAxisLength;

        const uint8_t axis = GetBoundsAxisIndex(m_activeOperation);

        SR_MATH_NS::AABB bounds = m_boundsDragStart;
        if (m_activeOperation & GizmoOperation::Alternative) {
            bounds.min[axis] = SR_MIN(m_boundsDragStart.min[axis] + distance, m_boundsDragStart.max[axis]);
        }
        else {
            bounds.max[axis] = SR_MAX(m_boundsDragStart.max[axis] + distance, m_boundsDragStart.min[axis]);
        }

        OnBoundsChanged(bounds);
        UpdateBoundsTransform();
    }
}
