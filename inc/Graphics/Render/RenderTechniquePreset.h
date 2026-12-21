//
// Created by Monika on 08.02.2026.
//

#ifndef SR_ENGINE_GRAPHICS_RENDER_TECHNIQUE_PRESET_H
#define SR_ENGINE_GRAPHICS_RENDER_TECHNIQUE_PRESET_H

#include <Graphics/Render/RenderTechnique.h>
#include <Graphics/Pass/PostProcessPass.h>

namespace SR_GRAPH_NS {
    class FileRenderTechniquePresetResource;

    /// @abstract @dontScript
    class RenderTechniqueLayerBase : public SR_UTILS_NS::Serializable, public SR_HTYPES_NS::RefObject<RenderTechniqueLayerBase> {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<RenderTechniqueLayerBase>;

        RenderTechniqueLayerBase() { }

        SR_NODISCARD SR_UTILS_NS::StringAtom GetLayerName() const noexcept { return layer; }

    public:
        /// @property
        SR_UTILS_NS::StringAtom layer;
        /// @property
        bool editorOnly = false;

    };

    /// @abstract @dontScript
    class RenderTechniquePresetIntegrationBase : public SR_UTILS_NS::Serializable, public SR_HTYPES_NS::RefObject<RenderTechniquePresetIntegrationBase> {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<RenderTechniquePresetIntegrationBase>;
        using Params = RenderTechniqueLoadParams;
        using Technique = FileRenderTechniquePresetResource;

        RenderTechniquePresetIntegrationBase() { }
    public:
        virtual void Integrate(const Technique& technique, const Params& params) const { }

    };

    class RenderTechniqueLayerMesh : public RenderTechniqueLayerBase {
        SR_CLASS()
    public:
        /// @property
        SR_UTILS_NS::Set<SR_UTILS_NS::StringAtom> allowedLayers;
        /// @property
        SR_UTILS_NS::Set<SR_UTILS_NS::StringAtom> disallowedLayers;
        /// @property
        bool mainRenderer = true;
        /// @property
        bool castShadows = false;
        /// @property
        bool applyShadows = false;
        /// @property
        bool colorBuffer = false;
        /// @property
        bool frustumCulling = true;

    };

    class RenderTechniqueLayerCustomPass : public RenderTechniqueLayerBase {
        SR_CLASS()
    public:
        /// @property @notNull
        BasePass::Ptr pass;

    };

    class RenderTechniquePresetIntegrationShadows : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

        /// Тени локальных источников: пресет качества и gl_Layer из вершинного шейдера
        SR_NODISCARD bool IsLocalShadowsEnabled(const Params& params) const;

    public:
        /// @property
        SR_UTILS_NS::StringAtom shadowMapControllerName = "DepthCascades";
        /// @property
        SR_UTILS_NS::StringAtom shaderVariableName = "shadowMap";
        /// @property
        SR_UTILS_NS::StringAtom localShadowMapControllerName = "LocalShadowMap";
        /// @property
        SR_UTILS_NS::StringAtom localShadowVariableName = "localShadowMap";

    private:
        /// @property
        SR_UTILS_NS::Set<SR_UTILS_NS::StringAtom> m_specialShadowLayers;

    };

    class RenderTechniquePresetIntegrationColorBuffer : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

    public:
        /// @property
        SR_UTILS_NS::StringAtom colorBufferControllerName = "ColorBuffer";
        /// @property
        uint32_t colorMultiplier = 5000;

    };

    class RenderTechniquePresetIntegrationAutoExposure : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

    };

    class RenderTechniquePresetIntegrationSSAO : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

        /// @property
        SR_UTILS_NS::StringAtom m_SSAOname = "SSAO";
        /// @property
        SR_UTILS_NS::StringAtom m_SSAOBlurname = "SSAOBlur";
    };

    /// Облака и туман рисуются одним общим проходом VolumetricsPass (буфер "Volumetrics"), интеграции только
    /// включают свою часть: проход создает первая из них, качество (разрешение) - наибольшее из двух
    class RenderTechniquePresetIntegrationVolumetricClouds : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

    };

    class RenderTechniquePresetIntegrationVolumetricFog : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

    };

    class RenderTechniquePresetIntegrationBloom : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

    public:
        /// @property
        SR_UTILS_NS::StringAtom bloomControllerName = "Bloom";
        /// @property
        SR_UTILS_NS::StringAtom shaderVariableName = "bloomMap";
        /// @property
        float_t threshold = 1.f;
        /// @property
        float_t knee = 0.5f;
        /// @property
        float_t clampMax = 64.f;
        /// @property
        float_t scatter = 0.7f;

    };

    class RenderTechniquePresetIntegrationSSR : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

    public:
        /// @property
        SR_UTILS_NS::StringAtom traceControllerName = "SSRTrace";
        /// @property
        SR_UTILS_NS::StringAtom resolveControllerName = "SSRResolve";
        /// @property
        SR_UTILS_NS::StringAtom shaderVariableName = "ssrMap";
        /// @property
        float_t thickness = 0.3f;
        /// @property
        float_t maxRoughness = 0.6f;
        /// @property
        float_t edgeFade = 0.1f;
        /// @property
        float_t blurRadius = 6.f;

    };

    /// Буфер векторов движения (RG16F, uv прошлого кадра - uv текущего) в разрешении сцены, по G-buffer.
    /// Создаётся только при ActiveGraphicsSettings::IsMotionVectorsEnabled.
    class RenderTechniquePresetIntegrationMotionVectors : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

    public:
        /// @property
        SR_UTILS_NS::StringAtom motionVectorsControllerName = "MotionVectors";

    };

    /// Слои с RenderLayerInfo::transparent рисуются не в offscreen, а в свой буфер (rgb - цвет с умноженной
    /// альфой, a - покрытие), который post-process накладывает после облаков и тумана, а bloom учитывает.
    /// Глубину сцены шейдеры читают из G-buffer сами: у буфера своя глубина. Ставить после всех интеграций,
    /// вставляющих проходы сразу за offscreen, иначе они окажутся после него.
    class RenderTechniquePresetIntegrationTransparent : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

    public:
        /// @property
        SR_UTILS_NS::StringAtom transparentControllerName = "Transparent";

    };

    class RenderTechniquePresetIntegrationMainView : public RenderTechniquePresetIntegrationBase {
        SR_CLASS()
    public:
        void Integrate(const Technique& technique, const Params& params) const override;

    private:
        void AddLayers(
            GroupPass& groupPass,
            const Technique& technique,
            const Params& params,
            bool useOffscreenRender,
            bool isSceneView) const;

    public:
        /// @property
        SR_UTILS_NS::StringAtom offscreenControllerName = "Offscreen";
        /// @property
        uint8_t mainRenderColorLayers = 1;
        /// @property
        PostProcessPass::Ptr defaultPostProcessPass;

    };

    class RenderTechniqueLayerSkybox : public RenderTechniqueLayerBase {
        SR_CLASS()
    };

    class RenderTechniqueLayerClearDepth : public RenderTechniqueLayerBase {
        SR_CLASS()
    };

    /// @extension(srptech)
    class FileRenderTechniquePresetResource : public IFileRenderTechniqueResource {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<FileRenderTechniquePresetResource>;
        using Params = RenderTechniqueLoadParams;

    public:
        static FileRenderTechniquePresetResource::Ptr Load(const SR_UTILS_NS::Path& path);

    public:
        const RenderTechniqueData& GetData(const Params& params) const noexcept override;
        RenderTechniqueData& GetInternalData() const noexcept { return m_data; }

        template<typename T> SR_NODISCARD SR_HTYPES_NS::Ref<T> FindIntegration() const noexcept {
            for (auto&& pIntegration : m_integrations) {
                if (pIntegration && pIntegration->GetMeta() == T::GetMetaStatic()) {
                    return SR_UTILS_NS::StaticPointerCast<T>(pIntegration);
                }
            }
            return nullptr;
        }

        SR_NODISCARD const SR_UTILS_NS::Vector<RenderTechniqueLayerBase::Ptr>& GetCustomLayers() const noexcept { return m_customLayers; }

    private:
        mutable RenderTechniqueData m_data;

        /// @property @notNull
        SR_UTILS_NS::Vector<RenderTechniquePresetIntegrationBase::Ptr> m_integrations;
        /// @property
        SR_UTILS_NS::Vector<RenderTechniqueLayerBase::Ptr> m_customLayers;

    };
}

#endif //SR_ENGINE_GRAPHICS_RENDER_TECHNIQUE_PRESET_H
