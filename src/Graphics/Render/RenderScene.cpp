//
// Created by Monika on 16.05.2022.
//

#include <Graphics/Render/RenderScene.h>
#include <Graphics/Render/RenderContext.h>
#include <Graphics/Render/RenderStrategy.h>
#include <Graphics/Memory/CameraManager.h>
#include <Graphics/Types/Camera.h>
#include <Graphics/Types/Shader.h>
#include <Graphics/Pipeline/ShaderUtils.h>
#include <Graphics/Font/Text.h>
#include <Graphics/Font/TextMesh.h>
#include <Graphics/Render/RenderTechnique.h>
#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Pipeline/FidelityFXLibrary.h>
#include <Graphics/Material/Material.h>
#include <Graphics/Render/DebugRenderer.h>
#include <Graphics/Lighting/LightSystem.h>
#include <Graphics/Window/Window.h>
#include <Graphics/Particles/ParticleSystem.h>

#include <Utils/Platform/Platform.h>
#include <Utils/Common/Numeric.h>
#include <Utils/Common/SubscriptionMessage.h>
#include <Utils/Resources/Yaml.h>
#include <Utils/ECS/GameObject.h>
#include <Utils/Debug.h>
#include <Utils/TypeTraits/Factory.h>
#include <Utils/TypeTraits/SRClassMeta.h>
#include <Utils/Events/Broadcaster.h>
#include <Utils/World/WorldShape.h>
#include <Utils/World/FloatingOrigin.h>
#include <Utils/World/CelestialSystem.h>
#include <Utils/World/Scene.h>

namespace SR_GRAPH_NS {
    RenderScene::RenderScene(const ScenePtr& scene, RenderContext* pContext)
        : m_scene(scene)
        , m_context(pContext)
    {
        m_dirtyFrames.SetAll();

        m_onResourceReloaded = SR_UTILS_NS::Broadcaster::Instance().Subscribe(SR_UTILS_NS::Events::EVENT_ON_RESOURCE_RELOADED_ID, [this](const SR_UTILS_NS::SubscriptionMessage& message) {
            if (m_renderStrategy) {
                m_renderStrategy->OnResourceReloaded(message.GetStringAtom("Id"));
            }
            SetDirty();
        });
    }

    RenderScene::~RenderScene() {
        SRAssert(!m_lightSystem && !m_technique && m_renderers.empty());
        m_renderStrategy.AutoFree();
        SRAssert(IsEmpty());
    }

    void RenderScene::Init() {
        if (auto&& pWindow = GetWindow()) {
            m_surfaceSize = pWindow->GetSize();
        }

        m_renderStrategy = new RenderStrategy(this);
        m_lightSystem = new LightSystem(GetThis());

        auto&& configPath = SR_UTILS_NS::ResourceManager::Instance().GetResPath().Concat("Engine/Configs/RenderScene.yml");
        if (configPath.IsFile()) {
            auto&& document = SR_UTILS_NS::Yaml::Document::Load(configPath);
            if (document.IsValid() && document.GetRoot()) {
                auto&& root = document.GetRoot();
                if (auto&& renderers = root.GetChild("renderers")) {
                    for (auto&& renderer : renderers.GetChildren()) {
                        auto&& rendererName = renderer.GetChild("name");
                        if (!rendererName.IsValid()) {
                            continue;
                        }
                        AddRenderer(rendererName.GetValueView());
                    }
                }
            }
            else {
                SR_ERROR("RenderScene::Init() : failed to load file \"{}\"", configPath.ToStringRef());
            }
        }
        else {
            SR_ERROR("RenderScene::Init() : file \"{}\" not found!", configPath.ToStringRef());
        }
    }

    void RenderScene::DeInit() {
        SR_SAFE_DELETE_PTR(m_lightSystem);

        for (auto&& pRenderer : m_renderers) {
            pRenderer->DeInit();
            pRenderer.AutoFree();
        }
        m_renderers.clear();
        SetTechnique(IRenderTechnique::Ptr());
    }

    void RenderScene::Render() {
        SR_TRACY_ZONE_N("Render scene");

        UpdateWorldParams();

        PrepareFrame();

        PrepareRender();

        m_hasDrawData = false;

        auto&& pPipeline = GetPipeline();

        if (pPipeline->IsDirty() || SR_PLATFORM_NS::GetType() == SR_UTILS_NS::PlatformType::Emscripten) {
            pPipeline->SetDirty(false);
            m_dirtyFrames.SetAll();
        }

        const uint8_t frameIndex = pPipeline->GetCurrentImageIndex();

        if (m_dirtyFrames.Test(frameIndex)) {
            GetPipeline()->OnFrameBuildBegin();
            GetPipeline()->BindCmdBuffer(SR_ID_INVALID);

            if (GetPipeline()->BeginCmdBuffer()) {
                Build();
                if (!m_hasDrawData) {
                    RenderBlackScreen(pPipeline.Get(), false);
                }
                GetPipeline()->EndCmdBuffer();
            }

            m_dirtyFrames.Reset(frameIndex);

            pPipeline->OnFrameBuildEnd();
        }

        /// [Временно перенесено в конец отрисовки]
        /// ImGui будет нарисован поверх независимо от порядка отрисовки.
        /// Однако, если его нарисовать в конце, то пользователь может
        /// изменить данные отрисовки сцены и сломать уже нарисованную сцену
        Overlay();

        Update();
        PostUpdate();

        m_isWorldParamsCached = false;
    }

    void RenderScene::UpdateWorldParams() {
        m_isWorldParamsCached = false;
        m_hasWorldShapeParams = false;

        m_worldOrigin = GetWorldOrigin();
        m_skyRotation = GetSkyRotation();

        m_isWorldParamsCached = true;
    }

    void RenderScene::SetDirty(const char* pCaller) {
        m_dirtyFrames.SetAll();
        GetPipeline()->SetDirty(true, pCaller);
    }

    bool RenderScene::IsDirty() const noexcept {
        return m_dirtyFrames.Any();
    }

    void RenderScene::SetDirtyCameras() {
        m_dirtyCameras = true;
    }

    bool RenderScene::IsEmpty() const {
        for (auto&& pRenderer : m_renderers) {
            if (!pRenderer->IsEmpty()) {
                return false;
            }
        }

        return m_cameras.empty();
    }

    RenderContext* RenderScene::GetContext() const {
        return m_context;
    }

    void RenderScene::Build() {
        SR_TRACY_ZONE_N("Build render");

        if (m_renderStrategy) {
            m_renderStrategy->ClearErrors();
        }

        SR_RENDER_TECHNIQUES_RETURN_CALL(Render)
    }

    void RenderScene::Update() {
        SR_TRACY_ZONE_N("Update render");

        m_frameClock = SR_HTYPES_NS::Time::Instance().Clock();
        ++m_frameNumber;
        m_previousWind = m_wind;
        m_wind = SR_UTILS_NS::WorldWind::FindState(m_scene.Get());
        if (m_frameNumber == 1) {
            m_previousWind = m_wind;
        }

        auto&& graphicsSettings = m_context->GetActiveGraphicsSettings();
        m_isMotionVectorsEnabled = graphicsSettings.IsMotionVectorsEnabled();
        if (m_isMotionVectorsEnabled) {
            const SR_MATH_NS::FVector3 worldOrigin = GetWorldOrigin();
            for (auto&& cameraInfo : m_cameras) {
                if (cameraInfo.pCamera) {
                    cameraInfo.pCamera->UpdateMotionHistory(m_frameNumber, worldOrigin);
                }
            }
        }

        const bool isJitterEnabled = graphicsSettings.IsProjectionJitterEnabled();
        auto&& upscalerLibrary = FidelityFXLibrary::Instance();
        for (auto&& cameraInfo : m_cameras) {
            if (!cameraInfo.pCamera) {
                continue;
            }

            const bool isUpscalerActive = upscalerLibrary.IsActive(graphicsSettings, &cameraInfo.pCamera->GetRenderParameters());
            const float_t renderScale = SR_CLAMP(graphicsSettings.GetRenderScale(isUpscalerActive), 0.25f, 1.f);
            uint32_t jitterPeriod = 8;
            /// Апскейлеру нужно 8 фаз сдвига на пиксель вывода: их число растёт с квадратом коэффициента апскейла
            if (isUpscalerActive) {
                jitterPeriod = static_cast<uint32_t>(SR_MATH_NS::Ceiling(8.f / (renderScale * renderScale)));
            }
            cameraInfo.pCamera->UpdateProjectionJitter(m_frameNumber, isJitterEnabled, renderScale, jitterPeriod);
        }

        for (auto&& pObject : m_motionHistoryQueue) {
            pObject->UpdateMotionHistory(m_frameNumber);
        }
        m_motionHistoryQueue.clear();

        const bool isPaused = m_scene && m_scene->IsPausedMode();
        m_particleUpdater.Update(isPaused ? 0.f : SR_HTYPES_NS::Time::Instance().DeltaTime() * (m_scene ? SR_MAX(m_scene->GetSpeed(), 0.f) : 1.f));

        /// Высота светил считается от верха под главной камерой (на сферическом мире он меняется с позицией)
        if (auto&& pCamera = GetMainCamera()) {
            /// Свет небесных тел зависит от расстояния до них и опорного тела, а не только от верха
            const bool hasCelestialSystem = SR_UTILS_NS::CelestialSystem::Find(m_scene.Get()) != nullptr;
            m_lightSystem->SetObserverUp(SR_UTILS_NS::WorldShape::FindUp(m_scene.Get(), pCamera->GetPosition()), hasCelestialSystem);
        }

        m_lightSystem->BeginFrame();

        auto&& pMainCamera = GetMainCamera();
        m_skyBodies.Update(m_scene.Get(), pMainCamera ? pMainCamera->GetFar() : 0.f);

        SR_RENDER_TECHNIQUES_CALL(Update)
    }

    void RenderScene::QueueMotionHistory(SR_GTYPES_NS::IRenderComponent* pObject) {
        m_motionHistoryQueue.emplace_back(pObject);
    }

    void RenderScene::RemoveMotionHistory(SR_GTYPES_NS::IRenderComponent* pObject) {
        m_motionHistoryQueue.erase_if([pObject](SR_GTYPES_NS::IRenderComponent* pQueued) {
            return pQueued == pObject;
        });
    }

    void RenderScene::UseWindUniforms(SR_GTYPES_NS::Shader& shader) const {
        shader.SetVec4(SHADER_WIND_VELOCITY, SR_MATH_NS::FVector4(m_wind.direction.x, m_wind.direction.y, m_wind.direction.z, m_wind.speed));
        shader.SetVec4(SHADER_WIND_GUSTS, SR_MATH_NS::FVector4(m_wind.gustOffset.x, m_wind.gustOffset.y, m_wind.gustOffset.z, 1.f / m_wind.gustSize));
        shader.SetVec4(SHADER_WIND_MOTION, SR_MATH_NS::FVector4(m_wind.gustStrength, m_wind.clock, m_wind.GetForce(), 0.f));

        if (m_isMotionVectorsEnabled) {
            auto&& wind = m_previousWind;
            shader.SetVec4(SHADER_PREVIOUS_WIND_VELOCITY, SR_MATH_NS::FVector4(wind.direction.x, wind.direction.y, wind.direction.z, wind.speed));
            shader.SetVec4(SHADER_PREVIOUS_WIND_GUSTS, SR_MATH_NS::FVector4(wind.gustOffset.x, wind.gustOffset.y, wind.gustOffset.z, 1.f / wind.gustSize));
            shader.SetVec4(SHADER_PREVIOUS_WIND_MOTION, SR_MATH_NS::FVector4(wind.gustStrength, wind.clock, wind.GetForce(), 0.f));
        }
    }

    SR_MATH_NS::FVector4 RenderScene::GetWorldShapeParams(const SR_MATH_NS::FVector3& viewPosition) const {
        if (!m_isWorldParamsCached) {
            return SR_UTILS_NS::WorldShape::FindShaderParams(m_scene.Get(), viewPosition);
        }

        if (!m_hasWorldShapeParams || std::memcmp(&m_worldShapeViewPosition, &viewPosition, sizeof(viewPosition)) != 0) {
            m_worldShapeParams = SR_UTILS_NS::WorldShape::FindShaderParams(m_scene.Get(), viewPosition);
            m_worldShapeViewPosition = viewPosition;
            m_hasWorldShapeParams = true;
        }

        return m_worldShapeParams;
    }

    SR_MATH_NS::FVector3 RenderScene::GetWorldOrigin() const {
        if (m_isWorldParamsCached) {
            return m_worldOrigin;
        }

        if (auto&& pFloatingOrigin = SR_UTILS_NS::FloatingOrigin::Find(m_scene.Get())) {
            return pFloatingOrigin->GetOriginApprox();
        }
        return SR_MATH_NS::FVector3();
    }

    SR_MATH_NS::FVector4 RenderScene::GetSkyRotation() const {
        if (m_isWorldParamsCached) {
            return m_skyRotation;
        }

        return SR_UTILS_NS::CelestialSystem::FindSkyRotation(m_scene.Get());
    }

    void RenderScene::PostUpdate() {
        SR_TRACY_ZONE_N("Post update render");

        for (auto&& pRenderer : m_renderers) {
            pRenderer->PostUpdate();
        }

        SR_RENDER_TECHNIQUES_CALL(PostUpdate)
    }

    void RenderScene::SetTechnique(const IRenderTechnique::Ptr& pTechnique) {
        if (m_technique) {
            m_technique->KillTechnique();
            m_technique = nullptr;
        }

        if ((m_technique = pTechnique)) {
            m_technique->SetRenderScene(GetThis());
        }

        SetDirty();
    }

    void RenderScene::SetTechnique(const SR_UTILS_NS::Path &path) {
        SRAssert2(GetContext()->GetPipeline(), "RenderScene::SetTechnique() : pipeline is nullptr!");
        if (path.empty()) {
            SetTechnique(IRenderTechnique::Ptr());
            return;
        }
        SetTechnique(FileRenderTechnique::Load(path, SR_GRAPH_NS::RenderTechniqueLoadParams()).StaticCast<IRenderTechnique>());
    }

    const RenderScene::WidgetManagers &RenderScene::GetWidgetManagers() const {
        return m_widgetManagers;
    }

    void RenderScene::Overlay() {
        SR_TRACY_ZONE;

        GetPipeline()->SetOverlayEnabled(OverlayType::ImGui, m_bOverlay);

        if (!m_bOverlay) {
            return;
        }

        SR_RENDER_TECHNIQUES_RETURN_CALL(Overlay)
    }

    void RenderScene::PrepareFrame() {
        if (m_dirtyCameras) {
            SortCameras();
        }

        GetPipeline()->SetCurrentRenderStrategy(m_renderStrategy.Get());

        SR_RENDER_TECHNIQUES_CALL(PrepareFrame)

        m_currentSkeleton = nullptr;
    }

    void RenderScene::PrepareRender() {
        SR_TRACY_ZONE;

        for (auto&& pRenderer : m_renderers) {
            pRenderer->Prepare();
        }

        if (m_renderStrategy) {
            m_renderStrategy->Prepare();
        }

        SR_RENDER_TECHNIQUES_CALL(PrepareRender)
    }

    void RenderScene::Register(RenderScene::WidgetManagerPtr pWidgetManager) {
        if (!pWidgetManager) {
            return;
        }

        pWidgetManager->SetRenderScene(GetThis());

        m_widgetManagers.emplace_back(pWidgetManager);
    }

    void RenderScene::Register(SR_GTYPES_NS::IRenderComponent* pObject) {
        if (!pObject) {
            SRHalt("RenderScene::Register() : mesh is nullptr!");
            return;
        }

        if (!pObject->GetMaterial()) {
            SetObjectMaterial(pObject);
        }

        if (!pObject->GetMaterial()) {
            SR_ERROR("RenderScene::Register() : mesh material and default material are nullptr!");
            return;
        }

        if (!pObject->GetMaterial()->IsValid()) {
            SR_ERROR("RenderScene::Register() : object have invalid material!\n\tScene object: {}",
                 (pObject->GetSceneObject() ? pObject->GetSceneObject()->GetName() : "nullptr")
            );
            return;
        }

        if (auto&& pText = dynamic_cast<SR_GTYPES_NS::Text*>(pObject); pText && !pText->GetFont()) {
            pText->SetFont("Engine/Fonts/CalibriL.ttf");
        }

        /// Меш мог быть зарегистрирован при инициализации дефолтных материалов
        if (!pObject->IsRenderObjectRegistered()) {
            m_renderStrategy->Register(pObject);
        }

        SetDirty();
    }

    void RenderScene::Remove(RenderScene::WidgetManagerPtr pWidgetManager) {
        if (!pWidgetManager) {
            return;
        }

        for (auto&& pIt = m_widgetManagers.begin(); pIt != m_widgetManagers.end(); ) {
            if (*pIt == pWidgetManager) {
                pIt = m_widgetManagers.erase(pIt);
                return;
            }
            else {
                ++pIt;
            }
        }

        SRHalt("RenderScene::RemoveWidgetManager() : the widget manager not found!");
    }

    void RenderScene::Register(const CameraPtr& pCamera) {
        CameraInfo info;

        if (auto&& pWindow = GetWindow()) {
            pCamera->UpdateProjection(pWindow->GetSize().x, pWindow->GetSize().y);
        }
        else {
            pCamera->UpdateProjection(m_surfaceSize.x, m_surfaceSize.y);
        }

        info.pCamera = pCamera;

        m_cameras.emplace_back(info);

        m_dirtyCameras = true;
    }

    void RenderScene::Remove(const CameraPtr& pCamera) {
        for (auto&& cameraInfo : m_cameras) {
            if (cameraInfo.pCamera != pCamera) {
                continue;
            }

            cameraInfo.pCamera = CameraPtr();
            m_dirtyCameras = true;

            return;
        }

        SRHalt("RenderScene::DestroyCamera() : the camera not found!");
    }

    void RenderScene::SortCameras() {
        SR_TRACY_ZONE;

        SetDirty();

        m_dirtyCameras = false;
        m_mainCamera = nullptr;

        m_offScreenCameras.clear();
        m_editorCameras.clear();

        /// Удаляем уничтоженные камеры
        for (auto pIt = m_cameras.begin(); pIt != m_cameras.end(); ) {
            if (!pIt->pCamera) {
                SR_LOG("RenderScene::SortCameras() : remove destroyed camera...");
                pIt = m_cameras.erase(pIt);
            }
            else {
                ++pIt;
            }
        }

        /// Ищем главную камеру и закадровые камеры
        for (auto&& cameraInfo : m_cameras) {
            if (!cameraInfo.pCamera->IsCameraActive()) {
                continue;
            }

            const auto priority = cameraInfo.pCamera->GetPriority();

            if (cameraInfo.pCamera->IsEditorCamera()) {
                m_editorCameras.emplace_back(cameraInfo.pCamera);
            }

            if (priority < 0) {
                m_offScreenCameras.emplace_back(cameraInfo.pCamera);
                continue;
            }

            /// Выбирается камера, чей приоритет выше
            if (!m_mainCamera || cameraInfo.pCamera->GetPriority() > m_mainCamera->GetPriority()) {
                m_mainCamera = cameraInfo.pCamera;
            }
        }

        /// TODO: убедиться, что сортируется так, как нужно
        std::stable_sort(m_offScreenCameras.begin(), m_offScreenCameras.end(), [](CameraPtr lhs, CameraPtr rhs) {
            return lhs->GetPriority() < rhs->GetPriority();
        });

        std::stable_sort(m_editorCameras.begin(), m_editorCameras.end(), [](CameraPtr lhs, CameraPtr rhs) {
            return lhs->GetPriority() < rhs->GetPriority();
        });

        if (SR_UTILS_NS::Debug::Instance().GetLevel() >= SR_UTILS_NS::Debug::Level::Full) {
            SR_LOG("RenderScene::SortCameras() : cameras was sorted");
        }
    }

    const RenderScene::PipelinePtr& RenderScene::GetPipelineRef() const {
        return GetContext()->GetPipeline();
    }

    const RenderScene::PipelinePtr& RenderScene::GetPipeline() const {
        return GetContext()->GetPipeline();
    }

    RenderScene::PipelinePtr RenderScene::GetPipeline() {
        return GetContext()->GetPipeline();
    }

    RenderScene::WindowPtr RenderScene::GetWindow() const {
        return GetContext()->GetWindow();
    }

    void RenderScene::RenderBlackScreen(Pipeline* pPipeline, bool randomColor) {
        SR_TRACY_ZONE;

        pPipeline->SetCurrentFrameBuffer(nullptr);
        pPipeline->BindFrameBuffer(nullptr);

        if (randomColor) {
            pPipeline->ClearBuffers(
                SR_UTILS_NS::Random::Instance().Float(0.f, 1.f),
                SR_UTILS_NS::Random::Instance().Float(0.f, 1.f),
                SR_UTILS_NS::Random::Instance().Float(0.f, 1.f),
                1.f,
                1.f,
                1
            );
        }
        else {
            pPipeline->ClearBuffers(0.5f, 0.5f, 0.5f, 1.f, 1.f, 1);
        }

        pPipeline->BeginRender();
        {
            pPipeline->SetViewport();
            pPipeline->SetScissor();
        }
        pPipeline->EndRender();
    }

    bool RenderScene::IsOverlayEnabled() const {
        return m_bOverlay;
    }

    void RenderScene::SetOverlayEnabled(bool enabled) {
        m_bOverlay = enabled;
    }

    RenderScene::CameraPtr RenderScene::GetMainCamera() const {
        SR_TRACY_ZONE;
        if (!m_editorCameras.empty()) {
            return m_editorCameras.front();
        }

        return m_mainCamera ? m_mainCamera : GetFirstOffScreenCamera();
    }

    RenderScene::CameraPtr RenderScene::GetGameCamera() const {
        /// Как в SortCameras, но без редакторных: главная может оказаться редакторной с большим приоритетом
        CameraPtr pBest;
        for (auto&& cameraInfo : m_cameras) {
            auto&& pCamera = cameraInfo.pCamera;
            if (!pCamera || !pCamera->IsCameraActive() || pCamera->IsEditorCamera() || pCamera->GetPriority() < 0) {
                continue;
            }
            if (!pBest || pCamera->GetPriority() > pBest->GetPriority()) {
                pBest = pCamera;
            }
        }

        if (pBest) {
            return pBest;
        }

        for (auto&& pCamera : m_offScreenCameras) {
            if (!pCamera->IsEditorCamera()) {
                return pCamera;
            }
        }

        return nullptr;
    }

    RenderScene::CameraPtr RenderScene::GetFirstOffScreenCamera() const {
        if (m_offScreenCameras.empty()) {
            return nullptr;
        }

        return m_offScreenCameras.front();
    }

    void RenderScene::Synchronize() {
        SR_TRACY_ZONE;

        /// отладочной геометрией ничто не управляет, она уничтожается по истечению времени.
        /// ее нужно принудительно освобождать при закрытии сцены.

        if (!m_scene.Valid()) {
            for (auto&& pRenderer : m_renderers) {
                pRenderer->Clear();
            }
        }

        SortCameras();
    }

    void RenderScene::OnResize(const SR_MATH_NS::UVector2 &size) {
        m_surfaceSize = size;

        if (!m_context->GetWindow()->IsWindowCollapsed()) {
            for (auto&& cameraInfo : m_cameras) {
                if (!cameraInfo.pCamera) {
                    continue;
                }

                cameraInfo.pCamera->UpdateProjection(m_surfaceSize.x, m_surfaceSize.y);
            }
        }

        if (m_technique) {
            m_technique->OnResize(size);
        }
    }

    SR_MATH_NS::UVector2 RenderScene::GetSurfaceSize() const {
        return m_surfaceSize;
    }

    void RenderScene::ForEachTechnique(const SR_HTYPES_NS::Function<void(IRenderTechnique*)>& callback) {
        for (auto&& pCamera : m_offScreenCameras) {
            if (auto&& pRenderTechnique = pCamera->GetRenderTechnique()) {
                callback(pRenderTechnique);
            }
        }

        if (m_mainCamera) {
            if (auto &&pRenderTechnique = m_mainCamera->GetRenderTechnique()) {
                callback(pRenderTechnique);
            }
        }

        if (m_technique) {
            callback(m_technique.Get());
        }
    }

    IRenderer::Ptr RenderScene::AddRenderer(SR_UTILS_NS::StringAtom name) {
        if (GetRenderer(name)) {
            SR_WARN("RenderScene::AddRenderer() : renderer \"{}\" already exists!", name);
            return GetRenderer(name)->GetThis();
        }

        if (auto&& pIRenderer = SR_UTILS_NS::Factory::Instance().Create<IRenderer>(name.ToStringView())) {
            m_renderers.emplace_back(pIRenderer);
            pIRenderer->SetRenderScene(this);
            pIRenderer->Init();
            return pIRenderer;
        }

        return nullptr;
    }

    IRenderer* RenderScene::GetRenderer(SR_UTILS_NS::StringAtom name) const {
        for (auto&& pRenderer : m_renderers) {
            if (name == pRenderer->GetMeta()->GetFactoryName()) {
                return const_cast<IRenderer*>(pRenderer.Get());
            }
        }
        return nullptr;
    }

    void RenderScene::SetObjectMaterial(SR_GTYPES_NS::IRenderComponent* pObject) {
        auto&& pTransform = pObject->GetTransform();
        if (pTransform && pTransform->GetMeasurement() == SR_UTILS_NS::Measurement::Space2D) {
            if (pObject->GetMeta()->IsSameOrInherited(SR_GTYPES_NS::Text::GetClassStaticName())) {
                if (auto&& pMaterial = Material::CreateEmbedded()) {
                    pMaterial->SetShader("Engine/Shaders/UI/text.srsl");
                    pObject->SetMaterial(pMaterial);
                }
            }
            else if (pObject->GetMeta()->IsSameOrInherited(SR_GTYPES_NS::TextMesh::GetClassStaticName())) {
                if (auto&& pDefault = GetContext()->GetDefaultTextMeshMaterial()) {
                    pObject->SetMaterial(Material::Instantiate(pDefault));
                }
            }
            else if (auto&& pDefaultMat = GetContext()->GetDefaultUIMaterial()) {
                pObject->SetMaterial(Material::Instantiate(pDefaultMat));
            }
        }
        else {
            if (auto&& pText3D = dynamic_cast<SR_GTYPES_NS::Text*>(pObject)) {
                if (auto&& pMaterial = Material::CreateEmbedded()) {
                    pMaterial->SetShader("Engine/Shaders/UI/text.srsl");
                    pText3D->SetMaterial(pMaterial);
                }
            }
            else if (auto&& pParticleSystem = dynamic_cast<SR_GRAPH_NS::ParticleSystem*>(pObject)) {
                if (auto&& pMaterial = Material::CreateEmbedded()) {
                    pMaterial->SetShader("Engine/Shaders/Particle/particle.srsl");
                    pParticleSystem->SetMaterial(pMaterial);
                }
            }
            else if (auto&& pDefaultMat = GetContext()->GetDefaultMaterial()) {
                pObject->SetMaterial(Material::Instantiate(pDefaultMat));
            }
        }
    }

    void RenderScene::Remove(SR_GTYPES_NS::IRenderComponent* pObject) {
        m_renderStrategy->UnRegister(pObject);
        SetDirty();
    }

    void RenderScene::ReRegister(const RenderObjectRegistrationInfo& info) {
        m_renderStrategy->ReRegister(info);
        SetDirty();
    }

    RenderScene::CameraPtr RenderScene::GetCameraByIndex(uint32_t index) const {
        if (index < m_cameras.size()) {
            return m_cameras[index].pCamera;
        }
        return nullptr;
    }

    ParticleUpdater& RenderScene::GetParticleUpdater(){
        return m_particleUpdater;
    }
}
