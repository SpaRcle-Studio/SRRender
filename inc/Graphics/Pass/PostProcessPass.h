//
// Created by Monika on 07.08.2022.
//

#ifndef SR_ENGINE_GRAPHICS_POST_PROCESS_PASS_H
#define SR_ENGINE_GRAPHICS_POST_PROCESS_PASS_H

#include <Graphics/Pass/BasePass.h>
#include <Graphics/Pipeline/ShaderUtils.h>
#include <Graphics/Material/MaterialData.h>
#include <Graphics/Material/Material.h>

namespace SR_GTYPES_NS {
    class Shader;
}

namespace SR_GRAPH_NS {
    class SR_GRAPHICS_DLL_API PostProcessPass : public BasePass {
        SR_CLASS()
        using Super = BasePass;
        using ShaderPtr = SR_HTYPES_NS::Ref<SR_GTYPES_NS::Shader>;
    public:
        using Ptr = SR_HTYPES_NS::Ref<PostProcessPass>;

        /// Буфер полупрозрачных объектов (RenderTechniquePresetIntegrationTransparent)
        SR_INLINE_STATIC const SR_UTILS_NS::StringAtom TRANSPARENT_SAMPLER_NAME = "transparentMap";
        /// Векторы движения (RenderTechniquePresetIntegrationMotionVectors), читаются только отладочным выводом
        SR_INLINE_STATIC const SR_UTILS_NS::StringAtom MOTION_VECTORS_SAMPLER_NAME = "motionVectorsMap";
        /// Собранный HDR-кадр (SceneColorPass): с ним post-process не собирает кадр сам
        SR_INLINE_STATIC const SR_UTILS_NS::StringAtom SCENE_COLOR_SAMPLER_NAME = "sceneColorMap";

    public:
        ~PostProcessPass() override;

    public:
        bool Init() override;
        void OnResize(const SR_MATH_NS::UVector2& size) override;
        void OnMultisampleChanged() override;
        void SetShader(const SR_UTILS_NS::Path& path);
        virtual void UseConstants(SR_GTYPES_NS::Shader& shader){}

        bool PreRender() override;
        bool Render() override;
        void Update() override;
        bool Prepare() override;

        virtual void UseSSBO(){}

        SR_NODISCARD const BaseMaterial::Ptr& GetMaterial() const { return m_material; }
        SR_NODISCARD const SamplersPassData& GetSamplersData() const { return m_samplers; }
        SR_NODISCARD SamplersPassData& GetSamplersData() { return m_samplers; }

        void AddSSBOUsageFromPass(SR_UTILS_NS::StringAtom passName) { m_useSSBOFromPasses.emplace_back(passName); }
        /// Проход проецирует точки в G-buffer кадра сцены: PROJECTION_MATRIX с джиттером камеры, как у геометрии
        void SetProjectionJitter(bool enabled) { m_projectionJitter = enabled; }
        SR_NODISCARD bool IsProjectionJitter() const noexcept { return m_projectionJitter; }
        SR_NODISCARD const SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom>& GetSSBOUsagePasses() const noexcept { return m_useSSBOFromPasses; }

    protected:
        void UseSamplers(SR_GTYPES_NS::Shader& shader) override;
        virtual void UseSharedUniforms(SR_GTYPES_NS::Shader& shader) { }
        void SetRenderTechnique(SR_GRAPH_NS::IRenderTechnique* pRenderTechnique) override;
        void DeInit() override;

    protected:
        SR_UTILS_NS::Subscription m_onShaderReloaded;
        int32_t m_virtualDescriptor = SR_ID_INVALID;
        int32_t m_virtualUBO = SR_ID_INVALID;
        bool m_dirtyShader = true;
        bool m_isRendered = false;
        SR_SRSL_NS::ShaderParams m_shaderParams;
        uint64_t m_shaderMacrosRevision = 0;

        /// @property
        uint32_t m_vertices = 3;
        /// @property
        bool m_projectionJitter = false;
        /// @property
        SamplersPassData m_samplers;
        /// @property
        BaseMaterial::Ptr m_material;
        /// @property
        SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> m_useSSBOFromPasses;

    };
}

#endif //SR_ENGINE_GRAPHICS_POST_PROCESS_PASS_H
