//
// Created by Monika on 13.07.2022.
//

#ifndef SR_ENGINE_GRAPHICS_RENDER_CONTEXT_H
#define SR_ENGINE_GRAPHICS_RENDER_CONTEXT_H

#include <Graphics/Pipeline/PipelineType.h>
#include <Graphics/Settings/RenderSettings.h>
#include <Graphics/Settings/ActiveGraphicsSettings.h>
#include <Graphics/Material/FileMaterial.h>
#include <Graphics/Material/Material.h>

#include <Utils/World/Scene.h>
#include <Utils/Math/Vector2.h>
#include <Utils/Common/PassKey.h>

namespace SR_GTYPES_NS {
    class Framebuffer;
    class Shader;
    class Camera;
    class Texture;
    class Skybox;
    class RenderTarget;
}

namespace SR_GRAPH_NS {
    namespace Memory {
        class IGraphicsResource;
    }

    class BaseMaterial;
    class Window;
    class RenderScene;
    class IRenderTechnique;
    class Pipeline;

    /**
     * Здесь хранятся все контекстные ресурсы.
     * Исключение - меши, потому что они могут быть в нескольких экземплярах.
     */
    class SR_GRAPHICS_DLL_API RenderContext : public SR_HTYPES_NS::RefObject<RenderContext, SR_UTILS_NS::RefOwnership::External> {
        using RenderScenePtr = SR_HTYPES_NS::Ref<RenderScene>;
        using PipelinePtr = SR_HTYPES_NS::Ref<SR_GRAPH_NS::Pipeline>;
        using Super = SR_HTYPES_NS::RefObject<RenderContext, SR_UTILS_NS::RefOwnership::External>;
        using MaterialPtr = SR_HTYPES_NS::Ref<SR_GRAPH_NS::BaseMaterial>;
        using TexturePtr = SR_HTYPES_NS::Ref<SR_GTYPES_NS::Texture>;
        using SkyboxPtr = SR_HTYPES_NS::Ref<SR_GTYPES_NS::Skybox>;
        using FramebufferPtr = SR_HTYPES_NS::Ref<SR_GTYPES_NS::Framebuffer>;
        using CameraPtr = SR_GTYPES_NS::Camera*;
        using ShaderPtr = SR_HTYPES_NS::Ref<SR_GTYPES_NS::Shader>;
        using RenderTechniquePtr = SR_HTYPES_NS::Ref<IRenderTechnique>;
        using WindowPtr = SR_HTYPES_NS::Ref<Window>;
        using RenderScenes = SR_UTILS_NS::Vector<SR_UTILS_NS::Pair<SR_WORLD_NS::Scene::Ptr, RenderScenePtr>>;
        struct ShaderDefinition {
            SR_UTILS_NS::StringAtom define;
            SR_UTILS_NS::String value;
        };
        using Definitions = SR_UTILS_NS::Vector<ShaderDefinition>;
    public:
        using Ptr = SR_HTYPES_NS::Ref<RenderContext>;

    public:
        RenderContext();
        virtual ~RenderContext();

    public:
        void SwitchWindow(WindowPtr pWindow);

        void PrepareFrame();

        bool Update() noexcept;

        bool PreInit();
        bool IsAsyncEarlyInit();
        bool Init();
        void Close();

        void ReloadGraphicsSettings(bool reload = true);

        void SetDirty(const char* pCaller = __builtin_FUNCTION());

        void OnResize(const SR_MATH_NS::UVector2& size);
        void OnMultiSampleChanged();

    public:
        RenderScenePtr CreateScene(const SR_WORLD_NS::Scene::Ptr& scene);

        void Register(Memory::IGraphicsResource* pResource, SR_UTILS_NS::PassKey<Memory::IGraphicsResource>);

        void RegisterRenderTarget(SR_GTYPES_NS::RenderTarget* pRenderTarget);
        void UnRegisterRenderTarget(SR_GTYPES_NS::RenderTarget* pRenderTarget);
        SR_NODISCARD SR_GTYPES_NS::RenderTarget* FindRenderTarget(SR_UTILS_NS::StringAtom name) const;

        SR_NODISCARD bool IsFrustumCullingEnabled() const noexcept { return m_isFrustumCullingEnabled; }
        SR_NODISCARD bool IsEmpty() const;
        SR_NODISCARD bool IsDirty() const;
        SR_NODISCARD const RenderContext::PipelinePtr& GetPipeline() const;
        SR_NODISCARD RenderContext::PipelinePtr& GetPipeline();
        SR_NODISCARD WindowPtr GetWindow() const;
        SR_NODISCARD PipelineType GetPipelineType() const;
        SR_NODISCARD MaterialPtr GetDefaultMaterial() const;
        SR_NODISCARD MaterialPtr GetDefaultUIMaterial() const;
        SR_NODISCARD MaterialPtr GetDefaultTextMeshMaterial() const;
        SR_NODISCARD TexturePtr GetDefaultTexture() const;
        SR_NODISCARD TexturePtr GetNoneTexture() const;
        /// Белый массив из одного слоя для слотов sampler2DArray
        SR_NODISCARD TexturePtr GetNoneTextureArray() const;
        SR_NODISCARD ShaderPtr GetCurrentShader() const noexcept;
        SR_NODISCARD FramebufferPtr FindFramebuffer(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD FramebufferPtr FindFramebuffer(SR_UTILS_NS::StringAtom name, CameraPtr pCamera) const;
        SR_NODISCARD SR_MATH_NS::UVector2 GetWindowSize() const;
        SR_NODISCARD const SR_UTILS_NS::Vector<ShaderPtr>& GetShaders() const noexcept;
        SR_NODISCARD const SR_UTILS_NS::Vector<FramebufferPtr>& GetFramebuffers() const noexcept;
        SR_NODISCARD const SR_UTILS_NS::Vector<TexturePtr>& GetTextures() const noexcept;
        SR_NODISCARD const SR_UTILS_NS::Vector<RenderTechniquePtr>& GetRenderTechniques() const noexcept;
        SR_NODISCARD const SR_UTILS_NS::Vector<SkyboxPtr>& GetSkyboxes() const noexcept;
        SR_NODISCARD const RenderScenes& GetScenes() const noexcept { return m_scenes; }
        SR_NODISCARD const RenderSettingsPreset& GetSettingsPreset() const noexcept;
        SR_NODISCARD const Definitions& GetShaderMacros() const;
        /// Меняется вместе с GetShaderMacros, никогда не 0
        SR_NODISCARD uint64_t GetShaderMacrosRevision() const noexcept { return m_shaderMacrosRevision; }
        SR_NODISCARD const RenderSettings& GetSettings() const noexcept;
        SR_NODISCARD const ActiveGraphicsSettings& GetActiveGraphicsSettings() const noexcept { return m_activeGraphicsSettings; }
        SR_NODISCARD ActiveGraphicsSettings& GetActiveGraphicsSettings() noexcept { return m_activeGraphicsSettings; }
        SR_NODISCARD SR_UTILS_NS::StringAtom GetActivePreset() const noexcept { return m_activePreset; }
        SR_NODISCARD bool IsSrgbEnabled() const noexcept { return m_activeGraphicsSettings.sRGB; }
        SR_NODISCARD bool IsTextureCompressionEnabled() const noexcept { return m_activeGraphicsSettings.textureCompression; }
        SR_NODISCARD bool IsTextureCachingEnabled() const noexcept { return m_activeGraphicsSettings.textureCaching; }

        void SetActivePreset(SR_UTILS_NS::StringAtom name);
        void SetGraphicsSettings(const ActiveGraphicsSettings& settings, bool reload = true);
        /// Файл в данных пользователя проекта, его читает ReloadGraphicsSettings при запуске
        static bool SaveGraphicsSettings(const ActiveGraphicsSettings& settings);

        bool SetCurrentShader(ShaderPtr pShader);
        void GarbageCollect() { m_isNeedGarbageCollection = true; }

        SR_NODISCARD bool IsMacroDefined(SR_UTILS_NS::StringAtom define) const;

        void SetMacro(SR_UTILS_NS::StringAtom define, SR_UTILS_NS::Optional<SR_UTILS_NS::StringView> value = SR_UTILS_NS::NullOpt);
        void RemoveMacro(SR_UTILS_NS::StringAtom define);
        void SwitchMacro(SR_UTILS_NS::StringAtom define, bool enable) { if (enable) { SetMacro(define); } else { RemoveMacro(define); } }

        void ReloadShaders();
        void ReloadTextures();

    private:
        bool LoadDefaultResources();
        bool InitPipeline();

        SR_NODISCARD static SR_UTILS_NS::Path GetUserGraphicsSettingsPath();

    private:
        SR_UTILS_NS::StringAtom m_activePreset;

        SR_UTILS_NS::Vector<FramebufferPtr> m_framebuffers;
        SR_UTILS_NS::Vector<RenderTechniquePtr> m_techniques;
        SR_UTILS_NS::Vector<ShaderPtr> m_shaders;
        SR_UTILS_NS::Vector<TexturePtr> m_textures;
        SR_UTILS_NS::Vector<SkyboxPtr> m_skyboxes;
        Definitions m_definitions;
        uint64_t m_shaderMacrosRevision = 1;

        SR_UTILS_NS::Vector<SR_GTYPES_NS::RenderTarget*> m_renderTargets;

        RenderScenes m_scenes;

        WindowPtr m_window;

        ActiveGraphicsSettings m_activeGraphicsSettings;
        RenderSettings::Ptr m_renderSettings;
        SR_UTILS_NS::Subscription m_onSettingsReloaded;

        MaterialPtr m_defaultTextMeshMaterial;
        MaterialPtr m_defaultUIMaterial;
        MaterialPtr m_defaultMaterial;
        TexturePtr m_defaultTexture;
        TexturePtr m_noneTexture;
        TexturePtr m_noneTextureArray;

        PipelinePtr m_pipeline;

        bool m_isClosed = false;
        bool m_hasChangedFrameBuffers = false;

        bool m_isFrustumCullingEnabled = true;
        bool m_isNeedGarbageCollection = false;

    };
}

#endif //SR_ENGINE_GRAPHICS_RENDER_CONTEXT_H
