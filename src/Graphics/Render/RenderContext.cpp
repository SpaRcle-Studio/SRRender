//
// Created by Monika on 18.07.2022.
//

#include <Graphics/Render/RenderContext.h>
#include <Graphics/Render/RenderScene.h>
#include <Graphics/Render/IRenderTechnique.h>

#include <Graphics/Window/Window.h>
#include <Graphics/Memory/ShaderProgramManager.h>
#include <Graphics/Memory/DescriptorManager.h>
#include <Graphics/Memory/UBOManager.h>
#include <Graphics/Memory/CameraManager.h>
#include <Graphics/Memory/SSBOManager.h>

#include <Graphics/Pipeline/HeadlessPipeline.h>
#include <Graphics/Pipeline/FidelityFXLibrary.h>
#include <Graphics/Pass/FrameBufferPass.h>

#include <Graphics/Types/Framebuffer.h>
#include <Graphics/Types/Shader.h>
#include <Graphics/Types/Texture.h>
#include <Graphics/Types/Skybox.h>
#include <Graphics/Types/RenderTarget.h>

#if defined(SR_USE_VULKAN)
    #include <Graphics/Pipeline/Vulkan/VulkanPipeline.h>
#elif defined(SR_EMSCRIPTEN)
    #include <Graphics/Pipeline/WebGPU/WebGPUPipeline.h>
#endif

#include <Utils/Common/StoreUtils.h>
#include <Utils/Common/StringUtils.h>
#include <Utils/Common/Features.h>
#include <Utils/Common/CLIManager.h>
#include <Utils/Common/EnumReflector.h>
#include <Utils/Events/Broadcaster.h>
#include <Utils/Serialization/SRASerialization.h>
#include <Utils/Platform/Platform.h>

#ifdef SR_ENGINE_USE_MODULAR_BUILD
    template class SR_GRAPHICS_DLL_API SR_HTYPES_NS::Ref<SR_GRAPH_NS::RenderContext>;
#endif

namespace SR_GRAPH_NS {
    template<typename T> bool UpdateRenderResource(T& resourceList) noexcept {
        SR_TRACY_ZONE;

        bool dirty = false;

        if constexpr (std::is_same_v<T, SR_UTILS_NS::Vector<SR_HTYPES_NS::Ref<IRenderTechnique>>>) {
            for (auto&& pIt = std::begin(resourceList); pIt != std::end(resourceList); ) {
                SR_HTYPES_NS::Ref<IRenderTechnique> pRenderTechnique = *pIt;

                if (!pRenderTechnique) {
                    SRHalt("Render technique is nullptr!");
                    pIt = resourceList.erase(pIt);
                    dirty |= true;
                    continue;
                }

                if (pRenderTechnique->IsTechniqueDead()) {
                    pRenderTechnique->DeInitGraphicsResource();
                    pIt = resourceList.erase(pIt);
                    pRenderTechnique.AutoFree();
                    dirty |= true;
                }
                else {
                    ++pIt;
                }
            }
        }
        else if constexpr (std::is_same_v<T, SR_UTILS_NS::Vector<SR_HTYPES_NS::Ref<SR_GTYPES_NS::Framebuffer>>>) {
            for (auto&& pIt = std::begin(resourceList); pIt != std::end(resourceList); ) {
                SR_HTYPES_NS::Ref<SR_GTYPES_NS::Framebuffer> pFramebuffer = *pIt;

                if (!pFramebuffer) {
                    SRHalt("Framebuffer is nullptr!");
                    pIt = resourceList.erase(pIt);
                    dirty |= true;
                    continue;
                }

                if (pFramebuffer->IsFramebufferDead()) {
                    pFramebuffer->DeInitGraphicsResource();
                    pIt = resourceList.erase(pIt);
                    pFramebuffer.AutoFree();
                    dirty |= true;
                }
                else {
                    ++pIt;
                }
            }
        }
        else {
            for (auto pIt = std::begin(resourceList); pIt != std::end(resourceList); ) {
                if (*pIt && (*pIt)->GetCountUses() != 1) {
                    ++pIt;
                    continue;
                }

                auto pResource = *pIt;
                if (!pResource) {
                    SRHalt("Resource is nullptr!");
                    pIt = resourceList.erase(pIt);
                    continue;
                }

                pResource->Execute([&]() {
                    SRAssert(pResource->GetContainerParents().empty());
                    /// Ресурс необязательно имеет видеопамять, а лишь содержит другие ресурсы, например материал.
                    if (auto&& pGraphicsResource = dynamic_cast<Memory::IGraphicsResource*>(pResource.Get())) {
                        pGraphicsResource->DeInitGraphicsResource();
                    }
                    else {
                        SRHalt("Resource is not IGraphicsResource!");
                    }
                    pResource->RemoveUsePoint();
                    pIt = resourceList.erase(pIt);
                    /// После освобождения ресурса необходимо перестроить все контекстные сцены рендера.
                    dirty |= true;
                    return true;
                });
            }
        }

        return dirty;
    }

    RenderContext::RenderContext() { }

    bool RenderContext::Update() noexcept {
        SR_TRACY_ZONE;

        /**
         * Все ресурсы при завершении работы рендера должны остаться только с одним use-point'ом.
         * В противном случае память никогда не освободится.
        */

        bool dirty = false;

        /// Готовность апскейлера меняет состав техник
        if (FidelityFXLibrary::Instance().ConsumeLoadFinished()) {
            SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_ON_RENDER_SETTINGS_CHANGED_ID);
            SetDirty();
            m_isNeedGarbageCollection = true;
        }

        dirty |= UpdateRenderResource(m_techniques);
        dirty |= UpdateRenderResource(m_framebuffers);
        dirty |= UpdateRenderResource(m_shaders);
        dirty |= UpdateRenderResource(m_textures);
        dirty |= UpdateRenderResource(m_skyboxes);

        for (auto pIt = std::begin(m_scenes); pIt != std::end(m_scenes); ) {
            auto&& [pScene, pRenderScene] = *pIt;

            /// Нет смысла синхронизировать сцену рендера, так как она еще способна сама позаботиться о себе
            if (pScene.Valid()) {
                if (dirty) {
                    pRenderScene->SetDirty();
                }

                ++pIt;
                continue;
            }

            if (!pRenderScene) {
                ++pIt;
                continue;
            }

            /// Синхронизируем и проверяем, есть ли еще на сцене объекты
            pRenderScene->Synchronize();

            if (!pRenderScene->IsEmpty()) {
                ++pIt;
                continue;
            }

            pRenderScene->DeInit();

            UpdateRenderResource(m_techniques);

            /// Как только уничтожается основная сцена, уничтожаем сцену рендера
            SR_LOG("RenderContext::Update() : destroy render scene...");
            pRenderScene.AutoFree();
            pIt = m_scenes.erase(pIt);
        }

        return dirty;
    }

    bool RenderContext::Init() {
        SR_TRACY_ZONE;

        SR_INFO("RenderContext::Init() : initializing render context...");

        m_activePreset = SR_UTILS_NS::StoreUtils::User::GetString("RenderPreset", "Default");
        m_isFrustumCullingEnabled = SR_UTILS_NS::Features::Instance().Enabled("FrustumCulling");

        if (!InitPipeline()) {
            SR_ERROR("RenderContext::Init() : failed to initialize pipeline!");
            return false;
        }

        SR_INFO("RenderContext::Init() : active graphics pipeline:\n"
            "  Backend:                 {}\n"
            "  Render preset:           {}\n"
            "  VSync:                   {}\n"
            "  MSAA samples:            {}\n"
            "  Supported MSAA samples:  {}\n"
            "  Swapchain images:        {}\n"
            "  Frustum culling:         {}",
            SR_UTILS_NS::EnumReflector::ToStringAtom(m_pipeline->GetType()), m_activePreset,
            m_pipeline->IsVSyncEnabled(), m_pipeline->GetSamplesCount(), m_pipeline->GetSupportedSamples(), m_pipeline->GetSwapchainImagesCount(),
            m_isFrustumCullingEnabled);

        SR_INFO("RenderContext::Init() : initializing overlay...");

        if (m_window && !m_pipeline->InitOverlay()) {
            SR_ERROR("RenderContext::Init() : failed to initialize overlay!");
            return false;
        }

        Memory::UBOManager::Instance().SetPipeline(m_pipeline);
        Memory::CameraManager::Instance().SetPipeline(m_pipeline);
        Memory::ShaderProgramManager::Instance().SetPipeline(m_pipeline);

        SR_GRAPH_NS::SSBOManager::Instance().SetPipeline(m_pipeline);
        SR_GRAPH_NS::DescriptorManager::Instance().SetPipeline(m_pipeline);

        /// ----------------------------------------------------------------------------

        ImageMetaInfo imageMetaInfo;

        imageMetaInfo.format = ImageFormat::RGBA8_UNORM;
        imageMetaInfo.filter = TextureFilter::NEAREST;
        imageMetaInfo.compression = TextureCompression::None;
        imageMetaInfo.mipLevels = 1;
        imageMetaInfo.cpuUsage = false;
        imageMetaInfo.loadMode = SR_UTILS_NS::ResourceLoadMode::Sync;

        /// так как вписать в код данные текстуры невозможно, то она хранится в виде base64, текстура размером 1x1 белого цвета формата png
        /// RGBA = (255, 255, 255, 255): подставляется вместо не загруженных текстур, поэтому должна быть нейтральной
        /// (раньше была (232, 232, 232, 7) - объекты с HAS_ALPHA становились почти прозрачными до загрузки текстуры)
        const SR_UTILS_NS::StringView image = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAAC0lEQVR4nGP4DwQACfsD/fteaysAAAAASUVORK5CYII=";
        SR_UTILS_NS::String decodedImage;
        SR_UTILS_NS::StringUtils::Instance().Base64Decode(image, decodedImage);

        if ((m_noneTexture = SR_GTYPES_NS::Texture::LoadFromMemory(decodedImage, imageMetaInfo))) {
            m_noneTexture->AddUsePoint();
        }
        else {
            SR_ERROR("RenderContext::LoadDefaultResources() : failed to create none texture!");
            return false;
        }

        m_pipeline->SetNoneTextureId(m_noneTexture->GetId());

        if ((m_noneTextureArray = SR_GTYPES_NS::Texture::LoadArrayFromMemory(decodedImage, imageMetaInfo))) {
            m_noneTextureArray->AddUsePoint();
        }
        else {
            SR_ERROR("RenderContext::LoadDefaultResources() : failed to create none texture array!");
            return false;
        }

        m_pipeline->SetNoneTextureArrayId(m_noneTextureArray->GetId());

        /// ----------------------------------------------------------------------------

        if (SR_UTILS_NS::Features::Instance().Enabled("LoadDefaultGraphicsResources", true)) {
            if (!LoadDefaultResources()) {
                SR_ERROR("RenderContext::Init() : failed to load default resources!");
                return false;
            }
        }

        return true;
    }

    void RenderContext::Close() {
        SR_LOG("RenderContext::Close() : closing render context...");

        if (m_pipeline) {
            m_pipeline->WaitRenderIdle();
        }

        SRAssert2(!m_isClosed, "Render context is already closed!");
        m_isClosed = true;

        if (m_noneTexture) {
            m_noneTexture->RemoveUsePoint();
            m_noneTexture = nullptr;
        }

        if (m_noneTextureArray) {
            m_noneTextureArray->RemoveUsePoint();
            m_noneTextureArray = nullptr;
        }

        if (m_defaultTexture) {
            m_defaultTexture->RemoveUsePoint();
            m_defaultTexture = nullptr;
        }

        m_defaultMaterial.Reset();
        m_defaultUIMaterial.Reset();
        m_defaultTextMeshMaterial.Reset();

        if (m_renderSettings) {
            m_onSettingsReloaded.Reset();
            m_renderSettings->RemoveUsePoint();
            m_renderSettings.Reset();
        }

        uint32_t syncStep = 0;
        const uint32_t maxErrStep = 50;

        SR_UTILS_NS::ResourceManager::Instance().PullWatchers();
        SR_UTILS_NS::ResourceManager::Instance().ReloadResources(0.f);
        SR_UTILS_NS::ResourceManager::Instance().Update(true);

        while (!IsEmpty()) {
            SR_TRACY_ZONE_N("Sync free resources iteration");

            SR_SYSTEM_LOG("RenderContext::Close() : synchronizing resources (step {})", ++syncStep);

            while (Update()) {
                SR_NOOP;
            }

            SR_UTILS_NS::ResourceManager::Instance().Update(true);

            if (maxErrStep == syncStep) {
                SR_MAYBE_UNUSED auto&& debuggerInfo = SR_UTILS_NS::GetAliveEntityDebuggerInfo();
                SR_ERROR("RenderContext::Close() : [FATAL] resources can not be released! Render resources:\n"
                    "\tSkyboxes: {}\n"
                    "\tShaders: {}\n"
                    "\tRender techniques: {}\n"
                    "\tFrameBuffers: {}\n"
                    "\tTextures: {}",
                    m_skyboxes.size(), m_shaders.size(), m_techniques.size(), m_framebuffers.size(), m_textures.size()
                );

                SR_UTILS_NS::ResourceManager::Instance().PrintMemoryDump();
                SR_PLATFORM_NS::Terminate();
                break;
            }

            SR_HTYPES_NS::Thread::Sleep(50);
        }

        SR_LOG("RenderContext::Close() : render context successfully closed!");
    }

    RenderContext::RenderScenePtr RenderContext::CreateScene(const SR_WORLD_NS::Scene::Ptr& pScene) {
        SR_TRACY_ZONE;

        SRAssert2(!m_isClosed, "Render context is closed!");

        RenderScenePtr pRenderScene;

        if (pScene) {
            pRenderScene = new RenderScene(pScene, this);
            pRenderScene->Init();
            m_scenes.emplace_back(pScene, pRenderScene);
            pScene->SetModule("Render", pRenderScene.Get());
        }
        else {
            SR_ERROR("RenderContext::CreateScene() : scene is invalid!");
        }

        return pRenderScene;
    }

    void RenderContext::RegisterRenderTarget(SR_GTYPES_NS::RenderTarget* pRenderTarget) {
        if (m_renderTargets.find(pRenderTarget) != m_renderTargets.end()) {
            SRHalt("RenderContext::RegisterRenderTarget() : render target {} is already registered!", pRenderTarget->GetName());
            return;
        }
        m_renderTargets.emplace_back(pRenderTarget);
    }

    void RenderContext::UnRegisterRenderTarget(SR_GTYPES_NS::RenderTarget* pRenderTarget) {
        auto&& pIt = m_renderTargets.find(pRenderTarget);
        if (pIt != m_renderTargets.end()) {
            m_renderTargets.erase(pIt);
        }
        else {
            SRHalt("RenderContext::UnRegisterRenderTarget() : render target {} is not registered!", pRenderTarget->GetName());
        }
    }

    SR_GTYPES_NS::RenderTarget* RenderContext::FindRenderTarget(SR_UTILS_NS::StringAtom name) const {
        for (auto&& pRenderTarget : m_renderTargets) {
            if (pRenderTarget->GetName() == name) {
                return pRenderTarget;
            }
        }
        return nullptr;
    }

    void RenderContext::Register(Memory::IGraphicsResource* pResource, SR_UTILS_NS::PassKey<Memory::IGraphicsResource>) {
        SRAssert2(!m_isClosed, "RenderContext is closed");

        if (auto&& pIResource = dynamic_cast<SR_UTILS_NS::IResource*>(pResource)) {
            pIResource->AddUsePoint();
        }

        if (auto&& pFrameBuffer = dynamic_cast<SR_GTYPES_NS::Framebuffer*>(pResource)) {
            m_framebuffers.emplace_back(pFrameBuffer);
        }
        else if (auto&& pShader = dynamic_cast<SR_GTYPES_NS::Shader*>(pResource)) {
            m_shaders.emplace_back(pShader);
        }
        else if (auto&& pTexture = dynamic_cast<SR_GTYPES_NS::Texture*>(pResource)) {
            m_textures.emplace_back(pTexture);
        }
        else if (auto&& pTechnique = dynamic_cast<IRenderTechnique*>(pResource)) {
            m_techniques.emplace_back(pTechnique);
        }
        else if (auto&& pSkybox = dynamic_cast<SR_GTYPES_NS::Skybox*>(pResource)) {
            m_skyboxes.emplace_back(pSkybox);
        }
        else {
            SRHalt("RenderContext::Register() : unknown resource type!");
        }
    }

    bool RenderContext::IsEmpty() const {
        if (m_defaultTexture || m_noneTexture || m_noneTextureArray || m_defaultMaterial || m_defaultTextMeshMaterial || m_defaultUIMaterial || m_renderSettings) {
            return false;
        }

        return
            m_shaders.empty() &&
            m_framebuffers.empty() &&
            m_textures.empty() &&
            m_skyboxes.empty() &&
            m_scenes.empty() &&
            m_techniques.empty();
    }

    const RenderContext::PipelinePtr& RenderContext::GetPipeline() const {
        return m_pipeline;
    }

    RenderContext::PipelinePtr& RenderContext::GetPipeline() {
        return m_pipeline;
    }

    PipelineType RenderContext::GetPipelineType() const {
        return m_pipeline->GetType();
    }

    RenderContext::MaterialPtr RenderContext::GetDefaultMaterial() const {
        return m_defaultMaterial;
    }

    RenderContext::MaterialPtr RenderContext::GetDefaultUIMaterial() const {
        return m_defaultUIMaterial;
    }

    RenderContext::MaterialPtr RenderContext::GetDefaultTextMeshMaterial() const {
        return m_defaultTextMeshMaterial;
    }

    void RenderContext::SetDirty(const char* pCaller) {
        for (auto&& [pScene, pRenderScene] : m_scenes) {
            pRenderScene->SetDirty(pCaller);
        }
        m_pipeline->SetDirty(true, pCaller);
    }

    RenderContext::TexturePtr RenderContext::GetDefaultTexture() const {
        return m_defaultTexture && m_defaultTexture->CanBeUsed() ? m_defaultTexture : m_noneTexture;
    }

    RenderContext::TexturePtr RenderContext::GetNoneTexture() const {
        return m_noneTexture;
    }

    RenderContext::TexturePtr RenderContext::GetNoneTextureArray() const {
        return m_noneTextureArray;
    }

    void RenderContext::OnResize(const SR_MATH_NS::UVector2& size) {
        SR_TRACY_ZONE;

        m_hasChangedFrameBuffers = true;

        if (m_pipeline) {
            m_pipeline->OnResize(size);
        }

        for (auto pIt = std::begin(m_scenes); pIt != std::end(m_scenes); ++pIt) {
            auto&& [pScene, pRenderScene] = *pIt;

            if (!pScene) {
                continue;
            }

            if (pRenderScene) {
                pRenderScene->OnResize(size);
            }
        }
    }

    SR_MATH_NS::UVector2 RenderContext::GetWindowSize() const {
        return m_window->GetSize();
    }

    RenderContext::FramebufferPtr RenderContext::FindFramebuffer(SR_UTILS_NS::StringAtom name, CameraPtr pCamera) const {
        SR_TRACY_ZONE;

        for (auto&& pTechnique : m_techniques) {
            if (pTechnique->GetCamera() != pCamera) {
                continue;
            }

            auto&& pController = pTechnique->GetFrameBufferController(name);
            if (pController) {
                return pController->GetFramebuffer();
            }
        }

        return nullptr;
    }

    RenderContext::FramebufferPtr RenderContext::FindFramebuffer(SR_UTILS_NS::StringAtom name) const {
        SR_TRACY_ZONE;

        for (auto&& pTechnique : m_techniques) {
            auto&& pController = pTechnique->GetFrameBufferController(name);
            if (pController) {
                return pController->GetFramebuffer();
            }
        }

        return nullptr;
    }

    RenderContext::ShaderPtr RenderContext::GetCurrentShader() const noexcept {
        return m_pipeline->GetCurrentShader();
    }

    bool RenderContext::SetCurrentShader(RenderContext::ShaderPtr pShader) {
        m_pipeline->SetCurrentShader(pShader.Get());

        if (pShader && !pShader->IsAvailable()) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("The shader was not bound and not available!");
            return false;
        }

        return true;
    }

    RenderContext::WindowPtr RenderContext::GetWindow() const {
        return m_window;
    }

    void RenderContext::PrepareFrame() {
        SR_TRACY_ZONE;

        if (m_pipeline) {
            m_pipeline->PrepareFrame();
        }

        for (auto&& pFrameBuffer : m_framebuffers) {
            m_hasChangedFrameBuffers |= pFrameBuffer->IsDirty();
            pFrameBuffer->Update();
        }

        if (m_noneTexture) {
            m_noneTexture->PrepareFrame();
        }

        if (m_noneTextureArray) {
            m_noneTextureArray->PrepareFrame();
        }

        if (m_defaultTexture) {
            m_defaultTexture->PrepareFrame();
        }

        for (auto&& pTexture : m_textures) {
            pTexture->PrepareFrame();
        }

        if (m_hasChangedFrameBuffers) {
            m_hasChangedFrameBuffers = false;
            m_isNeedGarbageCollection = true;
        }

        if (m_isNeedGarbageCollection) {
            SR_GRAPH_NS::Memory::ShaderProgramManager::Instance().CollectUnused();
            SR_GRAPH_NS::Memory::UBOManager::Instance().CollectUnused();
            SR_GRAPH_NS::DescriptorManager::Instance().CollectUnused();
            m_isNeedGarbageCollection = false;
        }

        SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_ON_PREPARE_FRAME);
    }

    const SR_UTILS_NS::Vector<RenderContext::ShaderPtr>& RenderContext::GetShaders() const noexcept {
        return m_shaders;
    }

    const SR_UTILS_NS::Vector<RenderContext::FramebufferPtr>& RenderContext::GetFramebuffers() const noexcept {
        return m_framebuffers;
    }

    const SR_UTILS_NS::Vector<RenderContext::TexturePtr>& RenderContext::GetTextures() const noexcept {
        return m_textures;
    }

    const SR_UTILS_NS::Vector<RenderContext::RenderTechniquePtr>& RenderContext::GetRenderTechniques() const noexcept {
        return m_techniques;
    }

    const SR_UTILS_NS::Vector<RenderContext::SkyboxPtr>& RenderContext::GetSkyboxes() const noexcept {
        return m_skyboxes;
    }

    void RenderContext::OnMultiSampleChanged() {
        SR_TRACY_ZONE;

        for (auto&& pFrameBuffer : m_framebuffers) {
            pFrameBuffer->SetDirty();
        }

        for (auto&& pRenderTechnique : m_techniques) {
            pRenderTechnique->OnMultisampleChanged();
        }
    }

    RenderContext::~RenderContext() {
        SRAssert2(IsEmpty(), "Render context is not empty!");

        if (m_pipeline) {
            m_pipeline->Destroy();
        }

        m_pipeline.AutoFree();
    }

    bool RenderContext::LoadDefaultResources() {
        if ((m_defaultTexture = CoreResLoader::Load<SR_GTYPES_NS::Texture>("Engine/Textures/default_improved.png"))) {
            m_defaultTexture->AddUsePoint();
        }
        else {
            SR_ERROR("RenderContext::LoadDefaultResources() : failed to load default texture!");
        }

        /// ----------------------------------------------------------------------------

        if (!((m_defaultMaterial = Material::Load(GetSettings().defaultMaterial)))) {
            SR_ERROR("RenderContext::LoadDefaultResources() : failed to load default material!");
        }

        if (!((m_defaultUIMaterial = Material::Load("Engine/Materials/UI/ui.mat")))) {
            SR_ERROR("RenderContext::LoadDefaultResources() : failed to load default UI material!");
        }

        if (!((m_defaultTextMeshMaterial = Material::Load("Engine/Materials/UI/text-mesh.mat")))) {
            SR_ERROR("RenderContext::LoadDefaultResources() : failed to load default text mesh material!");
        }

        /// ----------------------------------------------------------------------------

        if (!m_defaultMaterial || !m_defaultUIMaterial || !m_defaultTextMeshMaterial) {
            static const SR_UTILS_NS::Path templateMaterialPath = "Engine/Materials/template.mat";

            SR_INFO("RenderContext::LoadDefaultResources() : failed to load default materials! Creating template material at: " + templateMaterialPath.ToString());

            if (!SR_GRAPH_NS::FileMaterialResource::CreateTemplateMaterial(templateMaterialPath)) {
                SR_ERROR("RenderContext::LoadDefaultResources() : failed to create template material!");
            }
            else {
                SR_INFO("RenderContext::LoadDefaultResources() : template material created successfully! Use it for creating materials.");
            }
        }

        return true;
    }

    bool RenderContext::InitPipeline() {
        SR_TRACY_ZONE;

        SR_GRAPH("RenderContext::InitPipeline() : initializing the render pipeline...");

        if (!m_pipeline->Init()) {
            SR_ERROR("Engine::InitializeRender() : failed to initialize the pipeline!");
            return false;
        }

        if (!m_pipeline->PostInit()) {
            SR_ERROR("Engine::InitializeRender() : failed to post-initialize pipeline!");
            return false;
        }

        SR_LOG("Engine::InitializeRender() : vendor is "   + m_pipeline->GetVendor());
        SR_LOG("Engine::InitializeRender() : renderer is " + m_pipeline->GetRenderer());
        SR_LOG("Engine::InitializeRender() : version is "  + m_pipeline->GetVersion());

        return true;
    }

    bool RenderContext::IsDirty() const {
        for (auto&& [pScene, pRenderScene] : m_scenes) {
            if (pRenderScene->IsDirty()) {
                return true;
            }
        }

        return false;
    }

    void RenderContext::SwitchWindow(RenderContext::WindowPtr pWindow) {
        m_window = std::move(pWindow);
        m_pipeline->SwitchWindow(m_window);
    }

    const RenderSettingsPreset& RenderContext::GetSettingsPreset() const noexcept {
        SRAssert(m_renderSettings);
        return m_renderSettings->GetPreset(m_activePreset);
    }

    const RenderContext::Definitions& RenderContext::GetShaderMacros() const {
        SR_THREAD_LOCAL static Definitions macros;
        macros = m_definitions;
        const auto& preset = GetSettingsPreset();
        for (const auto define : preset.shaderDefines) {
            if (macros.find_if([define](const auto& macro) { return macro.define == define; }) == macros.end()) {
                macros.emplace_back(define, SR_UTILS_NS::StringView{});
            }
        }
        return macros;
    }

    const RenderSettings& RenderContext::GetSettings() const noexcept {
        SRAssert(m_renderSettings);
        return *m_renderSettings;
    }

    void RenderContext::SetActivePreset(SR_UTILS_NS::StringAtom name) {
        if (m_activePreset == name) {
            return;
        }
        m_activePreset = name;
        SR_UTILS_NS::StoreUtils::User::SetString("RenderPreset", m_activePreset);
        ReloadShaders();
    }

    bool RenderContext::IsMacroDefined(SR_UTILS_NS::StringAtom define) const {
        return m_definitions.find_if([define](const auto& macro) { return macro.define == define; }) != m_definitions.end();
    }

    void RenderContext::SetMacro(SR_UTILS_NS::StringAtom define, SR_UTILS_NS::Optional<SR_UTILS_NS::StringView> value) {
        ++m_shaderMacrosRevision;

        for (auto&& macro : m_definitions) {
            if (macro.define == define) {
                if (value) {
                    macro.value = *value;
                }
                else {
                    macro.value.clear();
                }
                return;
            }
        }
        m_definitions.emplace_back(define, value ? *value : SR_UTILS_NS::StringView{});
    }

    void RenderContext::RemoveMacro(SR_UTILS_NS::StringAtom define) {
        if (auto it = m_definitions.find_if([define](const auto& macro) { return macro.define == define; }); it != m_definitions.end()) {
            m_definitions.erase(it);
            ++m_shaderMacrosRevision;
        }
    }

    void RenderContext::ReloadShaders() {
        /// Макросы зависят и от пресета RenderSettings
        ++m_shaderMacrosRevision;
        SR_UTILS_NS::ResourceManager::Instance().ReloadAll(SR_GTYPES_NS::Shader::GetClassStaticName());
        SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_ON_RENDER_SETTINGS_CHANGED_ID);
        SetDirty();
        m_isNeedGarbageCollection = true;
    }

    void RenderContext::ReloadTextures() {
        SR_UTILS_NS::ResourceManager::Instance().ReloadAll(SR_GTYPES_NS::Texture::GetClassStaticName());
        SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_ON_RENDER_SETTINGS_CHANGED_ID);
        SetDirty();
        m_isNeedGarbageCollection = true;
    }

    bool RenderContext::PreInit() {
        SR_TRACY_ZONE;
        SR_LOG("RenderContext::PreInit() : pre-initializing render context...");

        if (SR_UTILS_NS::CLIManager::Instance().IsHeadlessMode() || SR_UTILS_NS::Features::Instance().Enabled("HeadlessPipeline", false)) {
            SR_LOG("RenderContext::PreInit() : creating headless pipeline...");
            m_pipeline = new HeadlessPipeline(GetThis());
        }
        else {
        #if defined(SR_USE_VULKAN)
            SR_LOG("RenderContext::PreInit() : creating vulkan pipeline...");
            m_pipeline = new VulkanPipeline(GetThis());
        #elif defined(SR_EMSCRIPTEN)
            SR_LOG("RenderContext::PreInit() : creating webgpu pipeline...");
            m_pipeline = new WebGPUPipeline(GetThis());
        #else
            SR_WARN("RenderContext::PreInit() : no suitable pipeline found for this platform! Falling back to headless pipeline...");
            m_pipeline = new HeadlessPipeline(GetThis());
        #endif
        }

        SR_LOG("RenderContext::PreInit() : loading render settings...");

        m_renderSettings = RenderSettings::LoadOrCreate<RenderSettings>("Engine/Configs/RenderSettings.sras");
        if (!m_renderSettings) {
            SR_ERROR("RenderContext::PreInit() : failed to load render settings!");
            return false;
        }
        m_renderSettings->AddUsePoint();
        /// Только при старте: шейдерные программы и проекции камер должны совпадать с режимом глубины конвейера
        m_pipeline->SetReverseDepth(m_renderSettings->reverseDepth);
        ReloadGraphicsSettings(false);
        m_onSettingsReloaded = m_renderSettings->Subscribe(SR_UTILS_NS::IResource::RELOAD_DONE_EVENT, [this](auto&&) {
            ReloadShaders();
        });

        SR_LOG("RenderContext::PreInit() : pre-initializing the pipeline...");

        PipelinePreInitInfo pipelinePreInitInfo;
        pipelinePreInitInfo.appName = m_renderSettings->appName;
        pipelinePreInitInfo.engineName = m_renderSettings->engineName;
        pipelinePreInitInfo.samplesCount = m_activeGraphicsSettings.GetEffectiveMSAA();
        pipelinePreInitInfo.multisampling = SR_UTILS_NS::Features::Instance().Enabled("Multisampling", true);
        pipelinePreInitInfo.vsync = m_activeGraphicsSettings.vsync;

        if (pipelinePreInitInfo.samplesCount < 1) {
            SR_WARN("Engine::PreInit() : invalid multisampling count: {}. Set to 1.", pipelinePreInitInfo.samplesCount);
            pipelinePreInitInfo.samplesCount = 1;
        }

    #if defined(SR_WIN32)
        pipelinePreInitInfo.GLSLCompilerPath = SR_UTILS_NS::ResourceManager::Instance().GetResPath().Concat("Engine/Utilities/glslc.exe");
    #elif defined(SR_LINUX)
        pipelinePreInitInfo.GLSLCompilerPath = SR_UTILS_NS::ResourceManager::Instance().GetResPath().Concat("Engine/Utilities/glslc");
    #endif

        if (!m_pipeline->PreInit(pipelinePreInitInfo)) {
            SR_ERROR("Engine::PreInit() : failed to pre-initialize the pipeline!");
            return false;
        }

        return true;
    }

    SR_UTILS_NS::Path RenderContext::GetUserGraphicsSettingsPath() {
        return SR_PLATFORM_NS::GetApplicationUserDataDirectory()
            .Concat("User")
            .Concat(SR_PLATFORM_NS::GetApplicationInfo().project)
            .Concat("GraphicsSettings.sra");
    }

    bool RenderContext::SaveGraphicsSettings(const ActiveGraphicsSettings& settings) {
        SR_TRACY_ZONE;

        SR_UTILS_NS::SRASerializer serializer;
        settings.Save(serializer);

        auto&& path = GetUserGraphicsSettingsPath();
        if (!serializer.SaveToFile(path)) {
            SR_ERROR("RenderContext::SaveGraphicsSettings() : failed to save graphics settings to path: {}", path);
            return false;
        }

        return true;
    }

    void RenderContext::ReloadGraphicsSettings(bool reload) {
        auto&& path = GetUserGraphicsSettingsPath();

        if (path.IsFile()) {
            SR_LOG("RenderContext::ReloadGraphicsSettings() : loading active graphics settings from path: {}", path);
            SR_UTILS_NS::SRADeserializer deserializer;
            ActiveGraphicsSettings settings;
            if (!deserializer.LoadFromFile(path) || !settings.Load(deserializer)) {
                SR_ERROR("RenderContext::ReloadGraphicsSettings() : failed to load active graphics settings from path: {}", path);
            }
            else {
                SetGraphicsSettings(settings, reload);
            }
        }
        else {
            SR_LOG("RenderContext::ReloadGraphicsSettings() : active graphics settings file not found at path: {}", path);
            SetGraphicsSettings(GetSettings().GetDefaultGraphicsSettings(), reload);
        }
    }

    void RenderContext::SetGraphicsSettings(const ActiveGraphicsSettings& settings, bool reload) {
        SR_TRACY_ZONE;

        const bool needReloadTextures = m_activeGraphicsSettings.sRGB != settings.sRGB
            || m_activeGraphicsSettings.textureCompression != settings.textureCompression;

        ActiveGraphicsSettings shaderSettings = settings;
        shaderSettings.renderScale = m_activeGraphicsSettings.renderScale;
        shaderSettings.antiAliasing = m_activeGraphicsSettings.antiAliasing;
        shaderSettings.depthPrepass = m_activeGraphicsSettings.depthPrepass;
        shaderSettings.upscalerQuality = m_activeGraphicsSettings.upscalerQuality;
        shaderSettings.upscalerVersion = m_activeGraphicsSettings.upscalerVersion;

        const bool needReloadShaders = m_activeGraphicsSettings != shaderSettings
            || m_activeGraphicsSettings.IsMotionVectorsEnabled() != settings.IsMotionVectorsEnabled();
        const bool needRebuildTechniques = !SR_EQUALS(m_activeGraphicsSettings.renderScale, settings.renderScale)
            || m_activeGraphicsSettings.antiAliasing != settings.antiAliasing
            || m_activeGraphicsSettings.upscalerQuality != settings.upscalerQuality
            || m_activeGraphicsSettings.depthPrepass != settings.depthPrepass;
        m_activeGraphicsSettings = settings;
        m_activeGraphicsSettings.renderScale = SR_CLAMP(m_activeGraphicsSettings.renderScale, 0.25f, 1.f);
        uint8_t samples = 1;
        while (samples < 64 && samples * 2 <= m_activeGraphicsSettings.MSAA) {
            samples *= 2;
        }
        m_activeGraphicsSettings.MSAA = samples;
        m_activeGraphicsSettings.swapchainImages = SR_CLAMP(m_activeGraphicsSettings.swapchainImages, uint16_t(1), uint16_t(16));

        SR_INFO("RenderContext::SetGraphicsSettings() : graphics presentation settings:\n"
            "  VSync:            {}\n"
            "  MSAA samples:     {}\n"
            "  Anti-aliasing:    {}\n"
            "  Upscaler:         {}, version {}\n"
            "  Depth prepass:    {}\n"
            "  Motion vectors:   {}\n"
            "  Swapchain images: {}\n"
            "  Render scale:     {}",
            m_activeGraphicsSettings.vsync, m_activeGraphicsSettings.GetEffectiveMSAA(),
            SR_UTILS_NS::EnumReflector::ToStringAtom(m_activeGraphicsSettings.antiAliasing),
            SR_UTILS_NS::EnumReflector::ToStringAtom(m_activeGraphicsSettings.upscalerQuality),
            SR_UTILS_NS::EnumReflector::ToStringAtom(m_activeGraphicsSettings.upscalerVersion),
            m_activeGraphicsSettings.depthPrepass, m_activeGraphicsSettings.motionVectors,
            m_activeGraphicsSettings.swapchainImages, m_activeGraphicsSettings.renderScale);

        SR_INFO("RenderContext::SetGraphicsSettings() : active graphics settings:\n"
            "  Instancing:          {}\n"
            "  Shadow instancing:   {}\n"
            "  Post processing:     {}\n"
            "  HDR:                 {}\n"
            "  Auto exposure:       {}\n"
            "  sRGB:                {}\n"
            "  Texture compression: {}\n"
            "  Texture caching:     {}",
            settings.instancing, settings.shadowsInstancing, settings.postProcess, settings.hdr,
            settings.autoExposure, settings.sRGB, settings.textureCompression, settings.textureCaching);

        SR_INFO("RenderContext::SetGraphicsSettings() : graphics quality settings:\n"
            "  Shadows:           {}\n"
            "  Color buffer:      {}\n"
            "  SSAO:              {}\n"
            "  Volumetric clouds: {}\n"
            "  Volumetric fog:    {}\n"
            "  Bloom:             {}\n"
            "  SSR:               {}",
            SR_UTILS_NS::EnumReflector::ToStringAtom(settings.shadowsQuality),
            SR_UTILS_NS::EnumReflector::ToStringAtom(settings.colorBufferQuality),
            SR_UTILS_NS::EnumReflector::ToStringAtom(settings.SSAO),
            SR_UTILS_NS::EnumReflector::ToStringAtom(settings.volumetricClouds),
            SR_UTILS_NS::EnumReflector::ToStringAtom(settings.volumetricFog),
            SR_UTILS_NS::EnumReflector::ToStringAtom(settings.bloom),
            SR_UTILS_NS::EnumReflector::ToStringAtom(settings.SSR));

        SwitchMacro("SR_SRGB", m_activeGraphicsSettings.sRGB);
        SwitchMacro("SR_HDR", m_activeGraphicsSettings.hdr);
        SwitchMacro("SR_AUTO_EXPOSURE", m_activeGraphicsSettings.autoExposure);
        SwitchMacro("SR_SSAO", m_activeGraphicsSettings.SSAO != Quality::None);
        SwitchMacro("SR_VOLUMETRIC_CLOUDS", m_activeGraphicsSettings.volumetricClouds != Quality::None && m_activeGraphicsSettings.postProcess);
        SwitchMacro("SR_VOLUMETRIC_FOG", m_activeGraphicsSettings.volumetricFog != Quality::None && m_activeGraphicsSettings.postProcess);
        SwitchMacro("SR_BLOOM", m_activeGraphicsSettings.bloom != Quality::None && m_activeGraphicsSettings.postProcess && m_activeGraphicsSettings.hdr);
        SwitchMacro("SR_SSR", m_activeGraphicsSettings.SSR != Quality::None && m_activeGraphicsSettings.postProcess);
        SwitchMacro("SR_MOTION_VECTORS", m_activeGraphicsSettings.IsMotionVectorsEnabled());
        SwitchMacro("SR_SHADOWS_QUALITY_EXTREME", m_activeGraphicsSettings.shadowsQuality == Quality::Extreme);
        SwitchMacro("SR_CASCADE_SPHERICAL_SELECTION", GetSettings().GetShadowQualityPreset(m_activeGraphicsSettings.shadowsQuality).sphericalCascadeSelection);
        SwitchMacro("SR_REVERSE_DEPTH", m_pipeline && m_pipeline->IsReverseDepth());

        if (!reload) {
            return;
        }

        if (m_pipeline) {
            if (m_pipeline->IsVSyncEnabled() != m_activeGraphicsSettings.vsync) {
                m_pipeline->SetVSyncEnabled(m_activeGraphicsSettings.vsync);
            }
            m_pipeline->SetSampleCount(m_activeGraphicsSettings.GetEffectiveMSAA());
        }

        if (needReloadShaders) {
            ReloadShaders();
        }
        else if (needRebuildTechniques) {
            SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_ON_RENDER_SETTINGS_CHANGED_ID);
            SetDirty();
            m_isNeedGarbageCollection = true;
        }
        if (needReloadTextures) {
            ReloadTextures();
        }
    }

    bool RenderContext::IsAsyncEarlyInit() {
        return m_pipeline && m_pipeline->IsAsyncEarlyInit();
    }
}
