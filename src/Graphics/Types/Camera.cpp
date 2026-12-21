//
// Created by Nikita on 18.11.2020.
//

#include <Graphics/Types/Camera.h>
#include <Graphics/Memory/CameraManager.h>
#include <Graphics/Render/RenderScene.h>
#include <Graphics/Render/RenderContext.h>
#include <Graphics/Render/RenderTechnique.h>
#include <Graphics/Window/Window.h>
#include <Graphics/Pipeline/Pipeline.h>

#include <Utils/Platform/Platform.h>
#include <Utils/Events/Broadcaster.h>
#include <Utils/FileSystem/PathDataAccessor.h>

#include <Codegen/Camera.generated.hpp>

namespace SR_GTYPES_NS {
    Camera::Camera()
        : Super()
    { }

    Camera::~Camera() {
        m_onRenderSettingsChanged.Reset();
        SetRenderTechnique(SR_UTILS_NS::Path());
    }

    void Camera::OnAttached() {
        Super::OnAttached();

        m_onRenderSettingsChanged = SR_UTILS_NS::Broadcaster::Instance().Subscribe(SR_UTILS_NS::Events::EVENT_ON_RENDER_SETTINGS_CHANGED_ID, [this](auto&&) {
            m_hasErrors = false;
            RemoveTechnique();
        });

        if (auto&& pRenderScene = GetRenderScene()) {
            pRenderScene->Register(GetThis().DynamicCast<Camera>());
            m_isRegistered = true;
        }
        else {
            SRHalt("Render scene is invalid!");
        }
    }

    void Camera::OnDestroy() {
        RenderScene::Ptr pRenderScene = TryGetRenderScene();

        if (m_isRegistered && pRenderScene) {
            pRenderScene->Remove(GetThis().DynamicCast<Camera>());
        }

        Super::OnDestroy();
    }

    const SR_MATH_NS::Matrix4x4& Camera::GetInverseProjection() const {
        if (m_isInverseDirty) {
            SR_TRACY_ZONE;
            m_isInverseDirty = false;
            m_inverseProjection = m_projection.Inverse();
            m_inverseViewTranslate = m_viewTranslateMat.Inverse();
        }
        return m_inverseProjection;
    }

    const SR_MATH_NS::Matrix4x4& Camera::GetInverseViewTranslate() const {
        if (m_isInverseDirty) {
            SR_TRACY_ZONE;
            m_isInverseDirty = false;
            m_inverseProjection = m_projection.Inverse();
            m_inverseViewTranslate = m_viewTranslateMat.Inverse();
        }
        return m_inverseViewTranslate;
    }

    void Camera::UpdateMotionHistory(uint64_t frame, const SR_MATH_NS::FVector3& worldOrigin) {
        if (m_motionFrame == frame) {
            return;
        }

        const bool hasHistory = m_motionFrame != 0 && m_motionFrame + 1 == frame && !m_isMotionHistoryResetRequested;
        m_motionFrame = frame;
        m_isMotionHistoryReset = !hasHistory;
        m_isMotionHistoryResetRequested = false;
        m_previousMotion = m_currentMotion;

        m_currentMotion.viewTranslate = m_viewTranslateMat;
        m_currentMotion.projection = m_projection;
        m_currentMotion.position = m_position;
        m_currentMotion.worldOrigin = worldOrigin;

        if (!hasHistory) {
            m_previousMotion = m_currentMotion;
        }

        UpdateRenderProjection();
    }

    void Camera::ResetMotionHistory() {
        m_isMotionHistoryResetRequested = true;
    }

    void Camera::UpdateProjectionJitter(uint64_t frame, bool enabled, float_t renderScale) {
        static constexpr uint64_t jitterPeriod = 8;

        if (!enabled || m_viewportSizeInternal.HasZero()) {
            m_projectionJitter = SR_MATH_NS::FVector2();
            m_projectionJitterNDC = SR_MATH_NS::FVector2();
            UpdateRenderProjection();
            return;
        }

        /// Halton с индекса 1: в нуле обе координаты нулевые
        const uint32_t index = static_cast<uint32_t>(frame % jitterPeriod) + 1;
        m_projectionJitter = SR_MATH_NS::FVector2(Halton(index, 2) - 0.5f, Halton(index, 3) - 0.5f);

        SR_MATH_NS::FVector2 sceneScale = SR_MATH_NS::FVector2(renderScale);
        if (m_renderParameters.screenScale.has_value()) {
            sceneScale.x *= m_renderParameters.screenScale.value().x;
            sceneScale.y *= m_renderParameters.screenScale.value().y;
        }

        const float_t width = SR_MAX(static_cast<float_t>(m_viewportSizeInternal.x) * sceneScale.x, 1.f);
        const float_t height = SR_MAX(static_cast<float_t>(m_viewportSizeInternal.y) * sceneScale.y, 1.f);
        m_projectionJitterNDC = SR_MATH_NS::FVector2(2.f * m_projectionJitter.x / width, 2.f * m_projectionJitter.y / height);

        UpdateRenderProjection();
    }

    void Camera::UpdateRenderProjection() {
        m_renderProjection = m_projection;
        m_renderPreviousProjection = m_previousMotion.projection;

        /// Сдвиг в NDC после деления на w: x' = x + jitter * w для любой проекции
        for (int32_t column = 0; column < 4; ++column) {
            m_renderProjection[column].x += m_projectionJitterNDC.x * m_renderProjection[column].w;
            m_renderProjection[column].y += m_projectionJitterNDC.y * m_renderProjection[column].w;

            m_renderPreviousProjection[column].x += m_projectionJitterNDC.x * m_renderPreviousProjection[column].w;
            m_renderPreviousProjection[column].y += m_projectionJitterNDC.y * m_renderPreviousProjection[column].w;
        }
    }

    float_t Camera::Halton(uint32_t index, uint32_t base) {
        float_t result = 0.f;
        float_t fraction = 1.f;

        while (index > 0) {
            fraction /= static_cast<float_t>(base);
            result += fraction * static_cast<float_t>(index % base);
            index /= base;
        }

        return result;
    }

    SR_MATH_NS::FVector3 Camera::GetMotionOffset() const noexcept {
        return (m_currentMotion.position - m_previousMotion.position) + (m_currentMotion.worldOrigin - m_previousMotion.worldOrigin);
    }

    bool Camera::IsEditorCamera() const {
        return m_type == CameraType::Editor || m_type == CameraType::EditorPrefab;
    }

    bool Camera::QueryReverseDepth() const {
        auto&& pRenderScene = TryGetRenderScene();
        if (!pRenderScene) {
            return false;
        }

        auto&& pContext = pRenderScene->GetContext();
        if (!pContext || !pContext->GetPipeline()) {
            return false;
        }

        return pContext->GetPipeline()->IsReverseDepth();
    }

    IRenderTechnique* Camera::GetRenderTechnique() {
        if (m_renderTechnique.pTechnique || m_hasErrors) {
            return m_renderTechnique.pTechnique.Get();
        }

        SR_TRACY_ZONE;

        SR_UTILS_NS::Path path = GetRenderTechniquePath();

        auto&& pScene = TryGetRenderScene();
        if (!pScene) {
            return nullptr;
        }

        auto&& pContext = pScene->GetContext();

        if (path.IsEmpty()) {
            switch (m_type) {
                case CameraType::Main:
                    path = pContext->GetSettingsPreset().mainCameraRenderTechnique;
                    break;
                case CameraType::Editor:
                case CameraType::EditorPrefab:
                    path = pContext->GetSettingsPreset().editorCameraRenderTechnique;
                    break;
                default:
                    break;
            }
        }

        RemoveTechnique();

        if (path.IsEmpty()) {
            m_hasErrors = true;
            return nullptr;
        }

        RenderTechniqueLoadParams params;
        params.instancing = pContext->GetPipeline()->IsShaderViewportIndexLayerSupported();
        params.editor = IsEditorCamera();
        params.pRenderSettings = &pContext->GetSettings();
        params.sceneViewName = pContext->GetSettings().editorSceneImageName;
        params.activeGraphicsSettings = pContext->GetActiveGraphicsSettings();
        params.activeGraphicsSettings.CorrectByCameraRenderParameters(m_renderParameters);
        params.offscreen = GetPriority() < 0;
        params.pCameraParams = &m_renderParameters;
        m_renderTechnique.pTechnique = FileRenderTechnique::Load(path, params).StaticCast<IRenderTechnique>();

        if (m_renderTechnique.pTechnique) {
            m_renderTechnique.pTechnique->SetCamera(this);
        }
        else {
            SR_ERROR("Camera::GetRenderTechnique() : failed to load render technique from path: \"{}\"!", path);
            m_hasErrors = true;
        }

        return m_renderTechnique.pTechnique.Get();
    }

    const SR_UTILS_NS::Path& Camera::GetRenderTechniquePath() const {
        return m_renderTechnique.path;
    }

    Camera::RenderScenePtr Camera::TryGetRenderScene() const {
        SR_TRACY_ZONE;
        auto&& pScene = TryGetScene();
        if (!pScene) {
            return RenderScenePtr();
        }

        if (pScene->GetRefControlBlock()->IsAlive()) {
            return dynamic_cast<RenderScene*>(pScene->GetModule("Render"));
        }

        return RenderScenePtr();
    }

    Camera::RenderScenePtr Camera::GetRenderScene() const {
        auto&& renderScene = TryGetRenderScene();

        if (!renderScene) {
            SRHalt("Render scene is nullptr!");
        }

        return renderScene;
    }

    void Camera::UpdateView() noexcept {
        SR_TRACY_ZONE;

        m_isInverseDirty = true;
	#ifdef SR_EMSCRIPTEN
        m_viewMat = m_rotation.RotateY(SR_DEG(SR_PI)).Inverse().ToMat4x4();
	#else
        m_viewMat = m_rotation.RotateX(SR_DEG(SR_PI)).Inverse().ToMat4x4();
	#endif

        m_viewTranslateMat = m_viewMat.Translate(m_position.Inverse());
        m_viewDirection = m_rotation * SR_MATH_NS::FVector3(0, 0, 1);
        m_frustum = ExtractFrustum(m_cullingProjection * m_viewTranslateMat);
    }

    void Camera::UpdateProjectionInternal(bool nonResized) {
        SR_TRACY_ZONE;

        SR_MATH_NS::UVector2 targetResolution;
        if (m_useFixedSize) {
            targetResolution = m_fixedSize;
        }
        else {
            targetResolution = m_viewportSize;
        }

        /// Смена far/near/FOV при том же размере тоже должна пересчитать проекцию
        if (!nonResized && m_viewportSizeInternal == targetResolution) {
            return;
        }
        m_viewportSizeInternal = targetResolution;

        m_isInverseDirty = true;

        if (m_viewportSizeInternal.HasZero()) {
            m_aspect = 0.f;
        }
        else {
            m_aspect = static_cast<float_t>(m_viewportSizeInternal.x) / static_cast<float_t>(m_viewportSizeInternal.y);
        }

        m_reverseDepth = QueryReverseDepth();

        /// Отсечение всегда по обычной проекции: при reverse-Z проекция бесконечная, а far - дистанция отрисовки
        m_cullingProjection = SR_MATH_NS::Matrix4x4::Perspective(SR_RAD(m_FOV), m_aspect, m_near, m_far);

        if (m_reverseDepth) {
            m_projection = SR_MATH_NS::Matrix4x4::PerspectiveReverseInfinite(SR_RAD(m_FOV), m_aspect, m_near);
            m_projectionNoFOV = SR_MATH_NS::Matrix4x4::PerspectiveReverseInfinite(SR_RAD(45.f), m_aspect, m_near);
        }
        else {
            m_projection = m_cullingProjection;
            m_projectionNoFOV = SR_MATH_NS::Matrix4x4::Perspective(SR_RAD(45.f), m_aspect, m_near, m_far);
        }

	#ifdef SR_EMSCRIPTEN
        m_projection[0][0] = -m_projection[0][0];
        m_projectionNoFOV[0][0] = -m_projectionNoFOV[0][0];
        m_cullingProjection[0][0] = -m_cullingProjection[0][0];
	#endif

        UpdateRenderProjection();

        //////////////////////////////////////////////////////////////////////////////////////////////

        m_orthogonal = SR_MATH_NS::Matrix4x4::Identity();

        m_orthogonal[0][0] = 1.f;
        m_orthogonal[1][1] = -1.f;
        m_orthogonal[2][2] = 1.f / (m_far - m_near);

    #ifdef SR_EMSCRIPTEN
        m_orthogonal[3][2] = -m_near / (m_far - m_near);
    #else
        m_orthogonal[3][2] = m_near / (m_far - m_near);
    #endif

        if (!m_viewportSizeInternal.HasZero()) {
            m_pixelOrthogonal = SR_MATH_NS::Matrix4x4::Identity();
            m_pixelOrthogonal[0][0] =  2.0f / m_viewportSizeInternal.x;  // масштабируем X в [-1,1]
            m_pixelOrthogonal[2][2] = 1.f / (m_far - m_near);
            m_pixelOrthogonal[3][0] = -1.0f; // смещение X

        #ifdef SR_EMSCRIPTEN
            m_pixelOrthogonal[1][1] =  2.0f / m_viewportSizeInternal.y;
            m_pixelOrthogonal[3][2] = 0.0f;
            m_pixelOrthogonal[3][1] = -1.0f;
        #else
            m_pixelOrthogonal[1][1] = -2.0f / m_viewportSizeInternal.y;  // масштабируем Y в [-1,1] и переворачиваем, чтобы (0,0) был в верхнем левом
            m_pixelOrthogonal[3][2] = 0.0f;
            m_pixelOrthogonal[3][1] = 1.0f; // смещение Y
        #endif

            if (m_reverseDepth) {
                m_pixelOrthogonal = SR_MATH_NS::Matrix4x4::ReverseDepth() * m_pixelOrthogonal;
            }
        }

        if (m_reverseDepth) {
            m_orthogonal = SR_MATH_NS::Matrix4x4::ReverseDepth() * m_orthogonal;
        }

        //////////////////////////////////////////////////////////////////////////////////////////////

        UpdateView();

        if (m_renderTechnique.pTechnique) {
            if (nonResized) {
                m_renderTechnique.pTechnique->OnCameraParamsChanged();
            }
            else {
                m_renderTechnique.pTechnique->OnResize(m_viewportSizeInternal);
            }
        }
    }

    void Camera::OnResizedInternal() {
        UpdateProjectionInternal(false);
    }

    void Camera::UpdateProjection(uint32_t w, uint32_t h) {
        m_viewportSize = SR_MATH_NS::UVector2(w, h);
        UpdateProjectionInternal(false);
    }

    void Camera::SetFar(float_t value) {
        m_far = value;

        if (!m_viewportSizeInternal.HasZero()) {
            UpdateProjectionInternal(true);
        }
    }

    void Camera::SetNear(float_t value) {
        m_near = value;

        if (!m_viewportSizeInternal.HasZero()) {
            UpdateProjectionInternal(true);
        }
    }

    void Camera::SetFOV(float_t value) {
        m_FOV = value;

        if (!m_viewportSizeInternal.HasZero()) {
            UpdateProjectionInternal(true);
        }
    }

    void Camera::OnEnable() {
        if (auto&& renderScene = TryGetRenderScene()) {
            renderScene->SetDirtyCameras();
        }

        Super::OnEnable();
    }

    void Camera::OnDisable() {
        if (auto&& renderScene = GetRenderScene()) {
            renderScene->SetDirtyCameras();
        }

        Super::OnDisable();
    }

    void Camera::RemoveTechnique() {
        if (m_renderTechnique.pTechnique) {
            m_renderTechnique.pTechnique->KillTechnique();
            m_renderTechnique.pTechnique = nullptr;
        }
    }

    void Camera::OnMatrixDirty() {
        auto&& pTransform = GetTransform();
        if (!pTransform) {
            return;
        }

        pTransform->GetMatrix().Decompose(m_position, m_rotation);

        UpdateView();

        Super::OnMatrixDirty();
    }

    void Camera::SetRenderTechnique(const SR_UTILS_NS::Path& path) {
        RemoveTechnique();
        m_hasErrors = false;

        if (path.IsEmpty()) {
            m_renderTechnique.path = SR_UTILS_NS::Path();
        }
        else {
            m_renderTechnique.path = path.RemoveSubPath(SR_UTILS_NS::ResourceManager::Instance().GetResPath());
        }
    }

    void Camera::SetCameraType(CameraType type) {
        if (m_type == type) {
            return;
        }
        m_type = type;
        m_hasErrors = false;
        if (m_renderTechnique.path.empty()) {
            RemoveTechnique();
        }
    }

    void Camera::SetPriority(int32_t priority) {
        m_priority = priority;

        if (!m_parent) {
            return;
        }

        if (auto&& pRenderScene = TryGetRenderScene()) {
            pRenderScene->SetDirtyCameras();
        }
    }

    const SR_MATH_NS::FVector3& Camera::GetViewDirection() const {
        return m_viewDirection;
    }

    SR_MATH_NS::FVector3 Camera::GetViewDirection(const SR_MATH_NS::FVector3& pos) const noexcept {
        auto&& dir = m_position.Direction(pos);
        return m_rotation * SR_MATH_NS::FVector3(dir);
    }

    SR_MATH_NS::FVector3 Camera::GetViewPosition() const {
        return m_position;
    }

    void Camera::Update(float_t dt) {
        SR_TRACY_ZONE;

        Super::Update(dt);

        if (!IsEditorCamera()) {
            if (!m_isDisabledByEditor && GetScene()->IsEditorMode()) {
                if (RenderScene::Ptr pRenderScene = TryGetRenderScene()) {
                    m_isDisabledByEditor = true;
                    pRenderScene->SetDirtyCameras();
                }
            }
            else if (m_isDisabledByEditor && !GetScene()->IsEditorMode()) {
                if (RenderScene::Ptr pRenderScene = TryGetRenderScene()) {
                    m_isDisabledByEditor = false;
                    pRenderScene->SetDirtyCameras();
                }
            }
        }
    }

    void Camera::SetFixedSize(const SR_UTILS_NS::Optional<SR_MATH_NS::UVector2>& size) {
        m_fixedSize = size ? *size : SR_MATH_NS::UVector2();
        m_useFixedSize = size.has_value();
        UpdateProjectionInternal(false);
    }

    void Camera::Start() {
        Super::Start();
    }

    SR_MATH_NS::FPoint Camera::GetMousePos() const {
        return SR_PLATFORM_NS::GetMousePos();
    }

    SR_MATH_NS::Ray Camera::GetScreenRay(float_t x, float_t y, bool orthogonal) const {
        return GetScreenRay(SR_MATH_NS::FPoint(x, y), orthogonal);
    }

    SR_MATH_NS::Ray Camera::GetScreenRay(const SR_MATH_NS::FPoint& screenPos, bool orthogonal) const {
        SR_MATH_NS::Matrix4x4 viewProjInverse;

        if (orthogonal) {
            viewProjInverse = GetOrthogonal().Inverse();
        }
        else {
            viewProjInverse = (GetProjection() * GetViewTranslate()).Inverse();
        }

        SR_MATH_NS::Ray ray;

        const float_t x = 2.0f * screenPos.x - 1.0f;
        
    #ifdef SR_EMSCRIPTEN
        const float_t y = 1.0f - 2.0f * screenPos.y;
    #else
        const float_t y = 2.0f * screenPos.y - 1.0f;
    #endif

        /// При reverse-Z ближняя плоскость - 1, а 0 - бесконечность (w = 0), поэтому второй точкой луча берётся середина
        const float_t zNear = m_reverseDepth ? 1.f : 0.f;
        const float_t zFar = m_reverseDepth ? 0.5f : 1.f - SR_FLT_EPSILON;

        auto&& origin = viewProjInverse.TransformVector(SR_MATH_NS::FVector4(x, y, zNear, 1.0f));
        ray.origin = origin.XYZ() / origin.w;

        auto&& rayEnd = viewProjInverse.TransformVector(SR_MATH_NS::FVector4(x, y, zFar, 1.0f));
        rayEnd /= rayEnd.w;

        ray.direction = (rayEnd.XYZ() - ray.origin).Normalize();

        return ray;
    }

    SR_MATH_NS::FVector3 Camera::ScreenToWorldPoint(const SR_MATH_NS::FVector3& screenPos) const {
        auto&& ray = GetScreenRay(screenPos.x, screenPos.y);
        auto&& viewSpaceDir = GetViewTranslate() * SR_MATH_NS::FVector4(-ray.direction, 1.f);
        const float_t rayDistance = (SR_MAX(screenPos.z - GetNear(), 0.0f) / viewSpaceDir.z);
        return (ray.origin + ray.direction * rayDistance);
    }

    SR_MATH_NS::FVector3 Camera::ScreenToWorldPoint(const SR_MATH_NS::FPoint& screenPos) const {
        return ScreenToWorldPoint(screenPos,GetNear());
    }

    SR_MATH_NS::FVector3 Camera::ScreenToWorldPoint(const SR_MATH_NS::FPoint& screenPos, float_t depth) const {
        return ScreenToWorldPoint(SR_MATH_NS::FVector3(screenPos.x, screenPos.y, depth));
    }

    float_t Camera::CalculateScreenFactor(const SR_MATH_NS::Matrix4x4& modelMatrix, float_t sizeClipSpace, bool orthogonal) const {
        return CalculateScreenFactor(modelMatrix, GetViewTranslate(), sizeClipSpace, orthogonal);
    }

    float_t Camera::CalculateScreenFactor(const SR_MATH_NS::Matrix4x4& modelMatrix, const SR_MATH_NS::Matrix4x4& viewMatrix, float_t sizeClipSpace, bool orthogonal) const {
        SR_MATH_NS::Matrix4x4 mvp;

        if (orthogonal) {
            mvp = GetOrthogonal() * modelMatrix;
        }
        else {
            mvp = GetProjection() * viewMatrix * modelMatrix;
        }

        auto&& modelInverse = modelMatrix.Inverse();

        auto&& rightViewInverse = orthogonal ? SR_MATH_NS::Matrix4x4::Identity().Inverse().v.right : viewMatrix.Inverse().v.right;
        rightViewInverse = modelInverse.TransformVector(rightViewInverse.XYZ());

        const float_t aspectRatio = GetAspect();
        const float_t rightLength = mvp.GetSegmentLengthClipSpace(SR_MATH_NS::FVector3(), rightViewInverse.XYZ(), aspectRatio);

        return sizeClipSpace / rightLength;
    }

    SR_MATH_NS::FVector3 Camera::GetCameraEye() const {
        return GetViewTranslate().Inverse().v.position.XYZ();
    }

    SR_MATH_NS::FVector3 Camera::GetCameraDir() const {
        return GetViewTranslate().Inverse().v.dir.XYZ();
    }

    SR_MATH_NS::FRect Camera::GetViewportRect() const {
        if (m_viewportRect) {
            return *m_viewportRect;
        }
        return SR_MATH_NS::FRect(0.f, 0.f, m_viewportSizeInternal.CastToFloat());
    }

    const RenderTechniqueData& Camera::GetRenderTechniqueData() const {
        if (!m_renderTechnique.pTechnique) {
            static const RenderTechniqueData emptyData;
            return emptyData;
        }
        return m_renderTechnique.pTechnique->GetRenderTechniqueData();
    }

    bool Camera::IsCameraActive() const {
        return !m_isDisabledByEditor && IsActive();
    }

    void Camera::SetRenderParameters(const CameraRenderParameters& parameters) {
        m_renderParameters = parameters;
        RemoveTechnique();
    }
}
