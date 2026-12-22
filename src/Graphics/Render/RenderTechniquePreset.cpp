//
// Created by Monika on 08.02.2026.
//

#include <Graphics/Render/RenderTechniquePreset.h>
#include <Graphics/Pass/CascadedShadowMapPass.h>
#include <Graphics/Pass/LocalShadowMapPass.h>
#include <Graphics/Lighting/LightSystem.h>
#include <Graphics/Pass/ColorBufferPass.h>
#include <Graphics/Pass/FrameBufferPass.h>
#include <Graphics/Pass/SwapchainPass.h>
#include <Graphics/Pass/PostProcessPass.h>
#include <Graphics/Pass/FXAAPass.h>
#include <Graphics/Pass/AutoExposurePass.h>
#include <Graphics/Pass/SSAOPass.h>
#include <Graphics/Pass/BlurPass.h>
#include <Graphics/Pass/BloomPass.h>
#include <Graphics/Pass/SSRPass.h>
#include <Graphics/Pass/SceneDistancePass.h>
#include <Graphics/Pass/MotionVectorsPass.h>
#include <Graphics/Pass/SceneColorPass.h>
#include <Graphics/Pass/TemporalAAPass.h>
#include <Graphics/Pass/UpscalerPass.h>
#include <Graphics/Pass/VolumetricsPass.h>
#include <Graphics/Pass/MeshDrawerPass.h>
#include <Graphics/Pipeline/FidelityFXLibrary.h>
#include <Graphics/Settings/RenderSettings.h>
#include <Graphics/SRSL/ShaderVariables.h>

#include <Utils/ECS/LayerManager.h>

#include <Codegen/RenderTechniquePreset.generated.hpp>

namespace SR_GRAPH_NS {
    FileRenderTechniquePresetResource::Ptr FileRenderTechniquePresetResource::Load(const SR_UTILS_NS::Path& rawPath) {
        SR_TRACY_ZONE;
        return SR_UTILS_NS::Asset::Load<FileRenderTechniquePresetResource>(rawPath);
    }

    /// G-buffer слои Offscreen: 1 - покрытие/metallic/roughness, 2 - позиция, 3 - нормаль (см. Common/gbuffer.srsl)
    static void AddGBufferSamplers(SamplersPassData& samplers, SR_UTILS_NS::StringAtom offscreenName, bool withNormal) {
        auto&& add = [&](uint64_t index, SR_UTILS_NS::StringAtom id) {
            if (samplers.HasSampler(id)) {
                return;
            }
            SamplerData sampler;
            sampler.fboName = offscreenName;
            sampler.index = index;
            sampler.usageType = SamplerDataUsageType::FrameBufferColor;
            sampler.id = id;
            samplers.AddSampler(sampler);
        };

        add(1, "coverageMap");
        add(2, "positionMap");
        if (withNormal) {
            add(3, "normalMap");
        }
    }

    static SR_MATH_NS::FVector2 GetCameraScale(const RenderTechniqueLoadParams& params) {
        if (params.pCameraParams && params.pCameraParams->screenScale) {
            return params.pCameraParams->screenScale.value();
        }
        return SR_MATH_NS::FVector2(1.f);
    }

    static SR_MATH_NS::FVector2 GetSceneScale(const RenderTechniqueLoadParams& params) {
        return GetCameraScale(params) * params.activeGraphicsSettings.renderScale;
    }

    static const SR_UTILS_NS::StringAtom SCENE_DISTANCE_CONTROLLER_NAME = "SceneDistance";
    static const SR_UTILS_NS::StringAtom POST_PROCESSED_CONTROLLER_NAME = "PostProcessed";
    static const SR_UTILS_NS::StringAtom SCENE_COLOR_CONTROLLER_NAME = "SceneColor";
    static const SR_UTILS_NS::StringAtom SCENE_COLOR_PASS_NAME = "SceneColorPass";
    static const SR_UTILS_NS::StringAtom TAA_RESOLVE_CONTROLLER_NAME = "TAAResolve";
    static const SR_UTILS_NS::StringAtom TAA_RESOLVE_PASS_NAME = "TAAResolvePass";
    static const SR_UTILS_NS::StringAtom TAA_HISTORY_CONTROLLER_NAME = "TAAHistory";
    static const SR_UTILS_NS::StringAtom TAA_HISTORY_PASS_NAME = "TAAHistoryPass";
    static const SR_UTILS_NS::StringAtom UPSCALER_OUTPUT_CONTROLLER_NAME = "UpscalerOutput";
    static const SR_UTILS_NS::StringAtom UPSCALER_PASS_NAME = "UpscalerPass";

    static void AddFrameBufferSampler(SamplersPassData& samplers, SR_UTILS_NS::StringAtom fboName, uint64_t index, SR_UTILS_NS::StringAtom id) {
        SamplerData sampler;
        sampler.fboName = fboName;
        sampler.index = index;
        sampler.usageType = SamplerDataUsageType::FrameBufferColor;
        sampler.id = id;
        samplers.AddSampler(sampler);
    }

    /// RGBA16F без глубины в разрешении сцены, в конец техники
    static void AddSceneFrameBufferPass(RenderTechniqueData& data, const RenderTechniqueLoadParams& params, SR_UTILS_NS::StringAtom name, const BasePass::Ptr& pPass) {
        FrameBufferController::Ptr pController = new FrameBufferController();
        pController->SetName(name);
        pController->SetColorFormats({ ImageFormat::RGBA16_SFLOAT });
        pController->SetDepthEnabled(false);
        pController->SetSamples(1);
        if (params.pCameraParams && params.pCameraParams->screenSize) {
            pController->SetSize(params.pCameraParams->screenSize.value());
            pController->SetDynamicResizing(false);
        }
        pController->SetPreScale(GetSceneScale(params));
        data.frameBuffers.emplace_back(pController);

        FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
        pFrameBufferPass->SetCustomName(name);
        pFrameBufferPass->SetFrameBufferName(name);
        pFrameBufferPass->GetFrameBufferPassData().SetClearDepth(SR_UTILS_NS::Optional<float_t>());
        pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));
        pFrameBufferPass->AddPass(pPass);

        SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass));
    }

    /// Временному сглаживанию нужен собранный HDR-кадр до тонмаппинга: сборку делает SceneColorPass, а не post-process
    static bool IsSceneColorSeparate(const RenderTechniqueLoadParams& params) {
        return params.activeGraphicsSettings.IsTemporalAntiAliasing();
    }

    /// Пока библиотека AMD не загружена и при MSAA (FSR не читает глубину с несколькими сэмплами) вместо FSR работает TAA
    static bool IsFSREnabled(const RenderTechniqueLoadParams& params) {
        if (params.activeGraphicsSettings.GetEffectiveAntiAliasing() != AntiAliasing::FSR) {
            return false;
        }

        const bool isMultisamplingDisabled = params.pCameraParams && params.pCameraParams->multisampling && !params.pCameraParams->multisampling.value();
        if (params.activeGraphicsSettings.GetEffectiveMSAA() > 1 && !isMultisamplingDisabled) {
            return false;
        }

        auto&& library = FidelityFXLibrary::Instance();
        library.Request();
        return library.IsReady();
    }

    /// Проход, который накладывает на цвет сцены SSAO, SSR, объёмные эффекты и полупрозрачный буфер
    static PostProcessPass* FindSceneCompositePass(GroupPass& mainGroup) {
        if (auto&& pSceneColorPass = mainGroup.FindPassAs<PostProcessPass>(SCENE_COLOR_PASS_NAME)) {
            return pSceneColorPass;
        }
        return mainGroup.FindPassAs<PostProcessPass>(PostProcessPass::GetClassStaticName());
    }

    /// Общий для проходов пониженного разрешения буфер дистанции до сцены (половинное разрешение,
    /// см. Common/scene-distance.srsl). Создается один раз сразу после offscreen.
    /// Возвращает индекс, после которого вставлять проход-потребитель.
    static int32_t EnsureSceneDistancePass(GroupPass& mainGroup, RenderTechniqueData& data,
        const RenderTechniqueLoadParams& params, SR_UTILS_NS::StringAtom offscreenName
    ) {
        const int32_t existingIndex = mainGroup.IndexOfPass(SCENE_DISTANCE_CONTROLLER_NAME);
        if (existingIndex >= 0) {
            return existingIndex;
        }

        const int32_t offscreenIndex = mainGroup.IndexOfPass(offscreenName);
        if (offscreenIndex < 0) {
            return SR_ID_INVALID;
        }

        constexpr float_t preScale = 0.5f;

        FrameBufferController::Ptr pController = new FrameBufferController();
        pController->SetName(SCENE_DISTANCE_CONTROLLER_NAME);
        pController->SetColorFormats({ ImageFormat::R32_SFLOAT });
        pController->SetDepthEnabled(false);
        pController->SetSamples(1);

        if (params.pCameraParams && params.pCameraParams->screenSize) {
            pController->SetSize(params.pCameraParams->screenSize.value());
            pController->SetDynamicResizing(false);
        }
        pController->SetPreScale(GetSceneScale(params) * preScale);

        data.frameBuffers.emplace_back(pController);

        SceneDistancePass::Ptr pPass = new SceneDistancePass();
        pPass->SetCustomName("SceneDistancePass");
        AddGBufferSamplers(pPass->GetSamplersData(), offscreenName, false);

        FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
        pFrameBufferPass->SetCustomName(SCENE_DISTANCE_CONTROLLER_NAME);
        pFrameBufferPass->SetFrameBufferName(SCENE_DISTANCE_CONTROLLER_NAME);
        pFrameBufferPass->GetFrameBufferPassData().SetClearDepth(SR_UTILS_NS::Optional<float_t>());
        pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(1e6f, 0.f, 0.f, 1.f));
        pFrameBufferPass->AddPass(pPass.StaticCast<BasePass>());

        mainGroup.InsertPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass), static_cast<uint32_t>(offscreenIndex + 1));
        return offscreenIndex + 1;
    }

    static void AddSceneDistanceSampler(SamplersPassData& samplers) {
        SamplerData sampler;
        sampler.fboName = SCENE_DISTANCE_CONTROLLER_NAME;
        sampler.index = 0;
        sampler.usageType = SamplerDataUsageType::FrameBufferColor;
        sampler.id = "sceneDistanceMap";
        samplers.AddSampler(sampler);
    }

    const RenderTechniqueData& FileRenderTechniquePresetResource::GetData(const Params& params) const noexcept {
        SR_TRACY_ZONE;

        if (!params.pRenderSettings) {
            SR_ERROR("FileRenderTechniquePresetResource::GetData() : graphics settings is nullptr!");
            return m_data;
        }

        m_data = RenderTechniqueData();
        m_data.name = "Preset";
        m_data.pass = new GroupPass();

        for (auto&& pIntegration : m_integrations) {
            pIntegration->Integrate(*this, params);
        }

        return m_data;
    }

    void RenderTechniquePresetIntegrationShadows::Integrate(const Technique& technique, const Params& params) const {
        SR_TRACY_ZONE;

        auto&& data = technique.GetInternalData();

        const Quality shadowsQuality = params.activeGraphicsSettings.shadowsQuality;
        if (shadowsQuality == Quality::None) {
            return;
        }
        const ShadowQualityPreset& shadowPreset = params.pRenderSettings->GetShadowQualityPreset(shadowsQuality);

        const bool instancing = params.instancing &&
            shadowPreset.instancing &&
            params.activeGraphicsSettings.instancing &&
            params.activeGraphicsSettings.shadowsInstancing;

        FrameBufferController::Ptr pShadowMapController = new FrameBufferController();
        pShadowMapController->SetName(shadowMapControllerName);
        pShadowMapController->SetSize(SR_MATH_NS::IVector2(static_cast<int32_t>(shadowPreset.shadowMapResolution)));
        pShadowMapController->SetColorFormats({});
        pShadowMapController->GetFeatures().colorShaderRead = false;
        pShadowMapController->GetFeatures().depthShaderRead = true;
        pShadowMapController->SetDepthAspect(ImageAspect::Depth);
        pShadowMapController->SetSamples(1);
        pShadowMapController->SetDynamicResizing(false);

        if (instancing) {
            pShadowMapController->SetLayersCount(1);
            pShadowMapController->SetArrayLayersCount(shadowPreset.cascadesCount);
        }
        else {
            pShadowMapController->SetLayersCount(shadowPreset.cascadesCount);
            pShadowMapController->SetArrayLayersCount(1);
        }

        data.frameBuffers.emplace_back(pShadowMapController);

        FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
        pFrameBufferPass->SetCustomName(shadowMapControllerName);
        pFrameBufferPass->SetFrameBufferName(shadowMapControllerName);

        CascadedShadowMapPass::Ptr pShadowPass = new CascadedShadowMapPass();
        pShadowPass->SetCustomName(shadowMapControllerName);
        pShadowPass->SetCascadeCount(shadowPreset.cascadesCount);
        pShadowPass->SetSplitDepths(shadowPreset.split1, shadowPreset.split2, shadowPreset.split3);
        pShadowPass->SetMaxShadowDistance(shadowPreset.maxShadowDistance);
        pShadowPass->SetOneMeterUnit(shadowPreset.oneMeterUnit);
        pShadowPass->SetLightFrustumCount(shadowPreset.frustumCount);
        pShadowPass->SetFrustumCulling(shadowPreset.frustumCount > 0);
        pShadowPass->AddShaderDefine(SHADER_MACRO_SR_DEFINE_CASCADED_SHADOW_MAP_PASS);

        if (instancing) {
            pShadowPass->SetInstancing(true);
            pShadowPass->SetRenderLayers(1);
        }
        else {
            pShadowPass->SetInstancing(false);
            pShadowPass->SetRenderLayers(shadowPreset.cascadesCount);
        }

        auto&& layers = SR_UTILS_NS::LayerManager::Instance().GetLayersInfo();
        for (auto&& layerInfo : layers) {
            if (!params.IsLayerApplicable(layerInfo.name)) {
                continue;
            }

            if (!layerInfo.castShadows || (layerInfo.editorOnly && !params.editor)) {
                continue;
            }
            pShadowPass->GetAllowedLayers().insert(layerInfo.name);
        }

        //for (auto&& pLayer : technique.GetLayers()) {
        //    if (auto&& pMeshLayer = SR_UTILS_NS::DynamicPointerCast<RenderTechniqueLayerMesh>(pLayer)) {
        //        if (!pMeshLayer->castShadows || (pMeshLayer->editorOnly && !params.editor)) {
        //            continue;
        //        }
        //        for (auto&& layer : pMeshLayer->allowedLayers) {
        //            pShadowPass->GetAllowedLayers().insert(layer);
        //        }
        //        for (auto&& layer : pMeshLayer->disallowedLayers) {
        //            pShadowPass->GetDisallowedLayers().insert(layer);
        //        }
        //    }
        //}

        for (const SR_UTILS_NS::StringAtom& layer : m_specialShadowLayers) {
            pShadowPass->GetAllowedLayers().insert(layer);
        }

        pFrameBufferPass->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pShadowPass));
        SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass));

        if (!IsLocalShadowsEnabled(params)) {
            return;
        }

        const uint32_t localShadowLayers = SR_MIN(static_cast<uint32_t>(shadowPreset.localShadowLayers), LightSystem::LOCAL_SHADOW_LAYERS_MAX);

        FrameBufferController::Ptr pLocalShadowMapController = new FrameBufferController();
        pLocalShadowMapController->SetName(localShadowMapControllerName);
        pLocalShadowMapController->SetSize(SR_MATH_NS::IVector2(static_cast<int32_t>(shadowPreset.localShadowMapResolution)));
        pLocalShadowMapController->SetColorFormats({});
        pLocalShadowMapController->GetFeatures().colorShaderRead = false;
        pLocalShadowMapController->GetFeatures().depthShaderRead = true;
        pLocalShadowMapController->SetDepthAspect(ImageAspect::Depth);
        pLocalShadowMapController->SetSamples(1);
        pLocalShadowMapController->SetDynamicResizing(false);
        pLocalShadowMapController->SetLayersCount(1);
        pLocalShadowMapController->SetArrayLayersCount(localShadowLayers);
        data.frameBuffers.emplace_back(pLocalShadowMapController);

        FrameBufferPass::Ptr pLocalFrameBufferPass = new LocalShadowFrameBufferPass();
        pLocalFrameBufferPass->SetCustomName(localShadowMapControllerName);
        pLocalFrameBufferPass->SetFrameBufferName(localShadowMapControllerName);

        LocalShadowMapPass::Ptr pLocalShadowPass = new LocalShadowMapPass();
        pLocalShadowPass->SetCustomName(localShadowMapControllerName);
        pLocalShadowPass->SetCapacity(shadowPreset.localShadowLights, localShadowLayers, shadowPreset.localShadowMapResolution);
        pLocalShadowPass->SetFrustumCulling(true);
        pLocalShadowPass->AddShaderDefine(SHADER_MACRO_SR_DEFINE_CASCADED_SHADOW_MAP_PASS);
        pLocalShadowPass->AddShaderDefine(SHADER_MACRO_SR_DEFINE_LOCAL_SHADOW_MAP_PASS);

        for (const SR_UTILS_NS::StringAtom& layer : pShadowPass->GetAllowedLayers()) {
            pLocalShadowPass->GetAllowedLayers().insert(layer);
        }

        pLocalFrameBufferPass->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pLocalShadowPass));
        SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pLocalFrameBufferPass));
    }

    bool RenderTechniquePresetIntegrationShadows::IsLocalShadowsEnabled(const Params& params) const {
        const Quality shadowsQuality = params.activeGraphicsSettings.shadowsQuality;
        if (shadowsQuality == Quality::None || !params.instancing) {
            return false;
        }

        const ShadowQualityPreset& shadowPreset = params.pRenderSettings->GetShadowQualityPreset(shadowsQuality);
        return shadowPreset.localShadowLights > 0 && shadowPreset.localShadowLayers > 0 && shadowPreset.localShadowMapResolution > 0;
    }

    void RenderTechniquePresetIntegrationColorBuffer::Integrate(const Technique& technique, const Params& params) const {
       SR_TRACY_ZONE;

        auto&& data = technique.GetInternalData();
        const Quality colorBufferQuality = params.activeGraphicsSettings.colorBufferQuality;
        if (colorBufferQuality == Quality::None) {
            return;
        }
        const float_t colorBufferCoefficient = params.pRenderSettings->GetColorBufferResolutionCoefficient(colorBufferQuality);

        FrameBufferController::Ptr pColorBufferController = new FrameBufferController();
        pColorBufferController->SetName(colorBufferControllerName);
        pColorBufferController->SetPreScale(colorBufferCoefficient);
        pColorBufferController->SetSize(SR_MATH_NS::IVector2(1024));
        pColorBufferController->GetFeatures().colorTransferSrc = true;
        pColorBufferController->SetSamples(1);
        pColorBufferController->SetDynamicResizing(false);

        data.frameBuffers.emplace_back(pColorBufferController);

        FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
        pFrameBufferPass->SetCustomName(colorBufferControllerName);
        pFrameBufferPass->SetFrameBufferName(colorBufferControllerName);
        pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));

        ColorBufferPass::Ptr pColorBufferPass = new ColorBufferPass();
        pColorBufferPass->SetRenderLayers(1);
        pColorBufferPass->AddShaderDefine(SHADER_MACRO_SR_DEFINE_COLOR_PASS);
        pColorBufferPass->SetColorMultiplier(colorMultiplier);
        pColorBufferPass->SetRenderOnRequest(!params.editor);

        auto&& layers = SR_UTILS_NS::LayerManager::Instance().GetLayersInfo();
        for (auto&& layerInfo : layers) {
            if (!params.IsLayerApplicable(layerInfo.name)) {
                continue;
            }
            if (!layerInfo.colorBuffer || (layerInfo.editorOnly && !params.editor)) {
                continue;
            }
            pColorBufferPass->GetAllowedLayers().insert(layerInfo.name);
        }

        //for (auto&& pLayer : technique.GetLayers()) {
        //    if (auto&& pMeshLayer = SR_UTILS_NS::DynamicPointerCast<RenderTechniqueLayerMesh>(pLayer)) {
        //        if (!pMeshLayer->colorBuffer || (pMeshLayer->editorOnly && !params.editor)) {
        //            continue;
        //        }
        //        for (auto&& layer : pMeshLayer->allowedLayers) {
        //            pColorBufferPass->GetAllowedLayers().insert(layer);
        //        }
        //        for (auto&& layer : pMeshLayer->disallowedLayers) {
        //            pColorBufferPass->GetDisallowedLayers().insert(layer);
        //        }
        //    }
        //}

        pFrameBufferPass->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pColorBufferPass));
        SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass));
    }

    void RenderTechniquePresetIntegrationTransparent::Integrate(const Technique& technique, const Params& params) const {
        SR_TRACY_ZONE;

        if (!params.activeGraphicsSettings.postProcess) {
            return;
        }

        auto&& pMainViewIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationMainView>();
        if (!pMainViewIntegration) {
            SR_ERROR("RenderTechniquePresetIntegrationTransparent::Integrate() : failed to find main view integration!");
            return;
        }

        if (pMainViewIntegration->mainRenderColorLayers < 3) {
            SR_ERROR("RenderTechniquePresetIntegrationTransparent::Integrate() : main view has no position layer!");
            return;
        }

        auto&& data = technique.GetInternalData();
        auto&& pMainGroup = SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass);
        const SR_UTILS_NS::StringAtom offscreenName = pMainViewIntegration->offscreenControllerName;

        const int32_t offscreenIndex = pMainGroup->IndexOfPass(offscreenName);
        if (offscreenIndex < 0) {
            SRHalt("RenderTechniquePresetIntegrationTransparent::Integrate() : failed to find offscreen controller pass! Controller name: {}", offscreenName);
            return;
        }

        MeshDrawerPass::Ptr pMeshDrawerPass = new MeshDrawerPass();
        pMeshDrawerPass->AddShaderDefine(SHADER_MACRO_SR_DEFINE_TRANSPARENT_PASS);
        pMeshDrawerPass->SetProjectionJitter(true);
        AddGBufferSamplers(pMeshDrawerPass->GetSamplersData(), offscreenName, false);

        bool hasLayers = false;
        for (auto&& layerInfo : SR_UTILS_NS::LayerManager::Instance().GetLayersInfo()) {
            if (!layerInfo.transparent || !layerInfo.mainRenderer || layerInfo.isCustom || layerInfo.noPostProcess) {
                continue;
            }
            if (!params.IsLayerApplicable(layerInfo.name) || (layerInfo.editorOnly && !params.editor)) {
                continue;
            }
            pMeshDrawerPass->GetAllowedLayers().insert(layerInfo.name);
            pMeshDrawerPass->SetFrustumCulling(layerInfo.frustumCulling);
            hasLayers = true;
        }

        if (!hasLayers) {
            return;
        }

        FrameBufferController::Ptr pController = new FrameBufferController();
        pController->SetName(transparentControllerName);
        pController->SetColorFormats({ ImageFormat::RGBA16_SFLOAT });
        pController->SetSamples(1);
        /// Глубина остаётся включённой, хоть и пустая: в кадровом буфере без неё Vulkan-конвейер выключает смешивание

        if (params.pCameraParams && params.pCameraParams->screenSize) {
            pController->SetSize(params.pCameraParams->screenSize.value());
            pController->SetDynamicResizing(false);
        }
        pController->SetPreScale(GetSceneScale(params));

        data.frameBuffers.emplace_back(pController);

        FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
        pFrameBufferPass->SetCustomName(transparentControllerName);
        pFrameBufferPass->SetFrameBufferName(transparentControllerName);
        pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 0.f));
        pFrameBufferPass->AddPass(pMeshDrawerPass.StaticCast<BasePass>());

        pMainGroup->InsertPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass), static_cast<uint32_t>(offscreenIndex + 1));

        SamplerData sampler;
        sampler.fboName = transparentControllerName;
        sampler.index = 0;
        sampler.usageType = SamplerDataUsageType::FrameBufferColor;
        sampler.id = PostProcessPass::TRANSPARENT_SAMPLER_NAME;

        if (auto&& pCompositePass = FindSceneCompositePass(*pMainGroup)) {
            pCompositePass->GetSamplersData().AddSampler(sampler);
        }
        else {
            SR_ERROR("RenderTechniquePresetIntegrationTransparent::Integrate() : failed to find post process pass!");
        }

        /// У полупрозрачного нет своих векторов движения: его покрытие уменьшает вес истории
        if (auto&& pResolvePass = pMainGroup->FindPassAs<TemporalAAPass>(TAA_RESOLVE_PASS_NAME)) {
            pResolvePass->GetSamplersData().AddSampler(sampler);
        }

        /// Яркие частицы должны светиться: буфер добавляется в источник цепочки bloom
        if (auto&& pBloomIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationBloom>()) {
            const SR_UTILS_NS::StringAtom prefilterName(SR_FORMAT("{}Mip0Pass", pBloomIntegration->bloomControllerName));
            if (auto&& pPrefilterPass = pMainGroup->FindPassAs<BloomPass>(prefilterName)) {
                pPrefilterPass->GetSamplersData().AddSampler(sampler);
            }
        }
    }

    void RenderTechniquePresetIntegrationMotionVectors::Integrate(const Technique& technique, const Params& params) const {
        SR_TRACY_ZONE;

        if (!params.activeGraphicsSettings.IsMotionVectorsEnabled()) {
            return;
        }

        /// Слой векторов движения объектов идёт сразу за 4 слоями G-buffer (SR_SRSL_MOTION_VECTORS_OUT_LOCATION)
        auto&& pMainViewIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationMainView>();
        if (!pMainViewIntegration || pMainViewIntegration->mainRenderColorLayers != SR_SRSL_NS::SR_SRSL_MOTION_VECTORS_OUT_LOCATION) {
            SR_ERROR("RenderTechniquePresetIntegrationMotionVectors::Integrate() : main view integration with {} G-buffer layers not found!",
                SR_SRSL_NS::SR_SRSL_MOTION_VECTORS_OUT_LOCATION);
            return;
        }

        auto&& data = technique.GetInternalData();
        auto&& pMainGroup = SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass);

        const SR_UTILS_NS::StringAtom offscreenName = pMainViewIntegration->offscreenControllerName;
        const int32_t offscreenIndex = pMainGroup->IndexOfPass(offscreenName);
        if (offscreenIndex < 0) {
            SR_ERROR("RenderTechniquePresetIntegrationMotionVectors::Integrate() : failed to find offscreen pass!\n\tController name: {}", offscreenName);
            return;
        }

        FrameBufferController::Ptr pController = new FrameBufferController();
        pController->SetName(motionVectorsControllerName);
        pController->SetColorFormats({ ImageFormat::RG16_SFLOAT });
        pController->SetDepthEnabled(false);
        pController->SetSamples(1);

        if (params.pCameraParams && params.pCameraParams->screenSize) {
            pController->SetSize(params.pCameraParams->screenSize.value());
            pController->SetDynamicResizing(false);
        }
        pController->SetPreScale(GetSceneScale(params));

        data.frameBuffers.emplace_back(pController);

        MotionVectorsPass::Ptr pPass = new MotionVectorsPass();
        pPass->SetCustomName("MotionVectorsPass");
        pPass->SetProjectionJitter(true);
        AddGBufferSamplers(pPass->GetSamplersData(), offscreenName, false);

        SamplerData objectMotionSampler;
        objectMotionSampler.fboName = offscreenName;
        objectMotionSampler.index = SR_SRSL_NS::SR_SRSL_MOTION_VECTORS_OUT_LOCATION;
        objectMotionSampler.usageType = SamplerDataUsageType::FrameBufferColor;
        objectMotionSampler.id = "objectMotionMap";
        pPass->GetSamplersData().AddSampler(objectMotionSampler);

        FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
        pFrameBufferPass->SetCustomName(motionVectorsControllerName);
        pFrameBufferPass->SetFrameBufferName(motionVectorsControllerName);
        pFrameBufferPass->GetFrameBufferPassData().SetClearDepth(SR_UTILS_NS::Optional<float_t>());
        pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));
        pFrameBufferPass->AddPass(pPass.StaticCast<BasePass>());

        pMainGroup->InsertPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass), static_cast<uint32_t>(offscreenIndex + 1));

        if (auto&& pPostProcessPass = pMainGroup->FindPassAs<PostProcessPass>(PostProcessPass::GetClassStaticName())) {
            SamplerData sampler;
            sampler.fboName = motionVectorsControllerName;
            sampler.index = 0;
            sampler.usageType = SamplerDataUsageType::FrameBufferColor;
            sampler.id = PostProcessPass::MOTION_VECTORS_SAMPLER_NAME;
            pPostProcessPass->GetSamplersData().AddSampler(sampler);
        }

        if (auto&& pResolvePass = pMainGroup->FindPassAs<TemporalAAPass>(TAA_RESOLVE_PASS_NAME)) {
            AddFrameBufferSampler(pResolvePass->GetSamplersData(), motionVectorsControllerName, 0, PostProcessPass::MOTION_VECTORS_SAMPLER_NAME);
        }
    }

    void RenderTechniquePresetIntegrationMainView::AddLayers(GroupPass& groupPass,
        const Technique& technique,
        const Params& params,
        bool useOffscreenRender,
        bool isSceneView
    ) const {
        SR_TRACY_ZONE;

        auto&& pShadowIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationShadows>();
        /// Условия совпадают с отказами RenderTechniquePresetIntegrationTransparent::Integrate, иначе слой не нарисует никто
        const bool hasTransparentPass = useOffscreenRender && mainRenderColorLayers >= 3
            && technique.FindIntegration<RenderTechniquePresetIntegrationTransparent>();

        /// Глубину пишет проход перед первым непрозрачным MeshDrawerPass кадра сцены; UI и гизмо SceneView в нём не участвуют
        const bool useDepthPrepass = useOffscreenRender && !isSceneView && params.activeGraphicsSettings.depthPrepass;
        /// Джиттер только в буфере сцены: UI и гизмо SceneView, выбор мышью и тени рисуются без него
        const bool useProjectionJitter = useOffscreenRender && !isSceneView;
        MeshDrawerPass::Ptr pDepthPrepass = nullptr;

        MeshDrawerPass::Ptr pMeshDrawerPass = nullptr;
        SR_UTILS_NS::RenderLayerInfo lastMeshLayerInfo;
        auto&& layers = SR_UTILS_NS::LayerManager::Instance().GetLayersInfo();
        for (auto&& layerInfo : layers) {
            if (!params.IsLayerApplicable(layerInfo.name)) {
                continue;
            }

            if (layerInfo.editorOnly && !params.editor) {
                continue;
            }

            if (useOffscreenRender && layerInfo.noPostProcess != isSceneView) {
                continue;
            }

            if (hasTransparentPass && layerInfo.transparent && layerInfo.mainRenderer && !layerInfo.isCustom) {
                continue;
            }

            if (layerInfo.clearDepth) {
                ClearDepthAttachmentPass::Ptr pClearDepthPass = new ClearDepthAttachmentPass();
                pClearDepthPass->SetCustomName("ClearDepth_{}"_format(layerInfo.name));
                groupPass.AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pClearDepthPass));
            }

            if (layerInfo.mainRenderer && !layerInfo.isCustom) {
                const bool isPrepassedLayer = useDepthPrepass && !layerInfo.transparent;
                if (isPrepassedLayer && !pDepthPrepass) {
                    pDepthPrepass = new MeshDrawerPass();
                    pDepthPrepass->SetCustomName("DepthPrepass");
                    pDepthPrepass->AddShaderDefine(SHADER_MACRO_SR_DEFINE_DEPTH_PREPASS);
                    pDepthPrepass->SetProjectionJitter(useProjectionJitter);
                    groupPass.AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pDepthPrepass));
                }

                if (isPrepassedLayer) {
                    pDepthPrepass->GetAllowedLayers().insert(layerInfo.name);
                }

                if (!layerInfo.CompareParams(lastMeshLayerInfo)) {
                    pMeshDrawerPass = new MeshDrawerPass();
                    pMeshDrawerPass->SetCustomName("MeshDrawer_{}"_format(layerInfo.name));
                    pMeshDrawerPass->SetProjectionJitter(useProjectionJitter);
                    groupPass.AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pMeshDrawerPass));

                    if (isPrepassedLayer) {
                        pMeshDrawerPass->AddShaderDefine(SHADER_MACRO_SR_DEFINE_DEPTH_PREPASSED);
                    }

                    if (layerInfo.applyShadows && params.activeGraphicsSettings.shadowsQuality != Quality::None) {
                        if (pShadowIntegration) {
                            pMeshDrawerPass->AddShaderDefine(SHADER_MACRO_SR_DEFINE_USE_CASCADED_SHADOW_MAP);
                            SamplerData shadowSampler;
                            shadowSampler.fboName = pShadowIntegration->shadowMapControllerName;
                            shadowSampler.id = pShadowIntegration->shaderVariableName;
                            shadowSampler.usageType = SamplerDataUsageType::FrameBufferDepth;
                            pMeshDrawerPass->GetSamplersData().AddSampler(shadowSampler);
                            pMeshDrawerPass->GetUniformsData().shared.useFromPass.insert(pShadowIntegration->shadowMapControllerName);

                            if (pShadowIntegration->IsLocalShadowsEnabled(params)) {
                                pMeshDrawerPass->AddShaderDefine(SHADER_MACRO_SR_LOCAL_SHADOWS);
                                SamplerData localShadowSampler;
                                localShadowSampler.fboName = pShadowIntegration->localShadowMapControllerName;
                                localShadowSampler.id = pShadowIntegration->localShadowVariableName;
                                localShadowSampler.usageType = SamplerDataUsageType::FrameBufferDepth;
                                pMeshDrawerPass->GetSamplersData().AddSampler(localShadowSampler);
                            }
                        }
                    }
                    pMeshDrawerPass->SetFrustumCulling(layerInfo.frustumCulling);
                }

                pMeshDrawerPass->GetAllowedLayers().insert(layerInfo.name);
            }

            if (layerInfo.isCustom) {
                for (auto&& pLayer : technique.GetCustomLayers()) {
                    if (pLayer->GetLayerName() == layerInfo.name) {
                        if (auto&& pCustomPass = SR_UTILS_NS::DynamicPointerCast<RenderTechniqueLayerCustomPass>(pLayer); pCustomPass && pCustomPass->pass) {
                            BasePass::Ptr pPass = SR_UTILS_NS::Factory::Instance().Create<BasePass>(pCustomPass->pass->GetMeta()->GetFactoryName());
                            pCustomPass->pass->CloneTo(*pPass);
                            groupPass.AddPass(pPass);
                        }
                        break;
                    }
                }
            }

            lastMeshLayerInfo = layerInfo;
        }
    }

    void RenderTechniquePresetIntegrationMainView::Integrate(const Technique& technique, const Params& params) const {
        SR_TRACY_ZONE;

        GroupPass::Ptr pMainGroupPass;

        auto&& data = technique.GetInternalData();

        const bool useOffscreenRender = params.activeGraphicsSettings.postProcess;

        auto&& pMotionVectorsIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationMotionVectors>();
        const bool useFSR = useOffscreenRender && pMotionVectorsIntegration && IsFSREnabled(params);

        if (useOffscreenRender || params.editor || params.offscreen) {
            const SR_UTILS_NS::StringAtom fboName = useOffscreenRender ? offscreenControllerName : params.sceneViewName;

            FrameBufferPass::Ptr pFrameBuffer = new FrameBufferPass();
            pFrameBuffer->SetCustomName(fboName);
            pFrameBuffer->SetFrameBufferName(fboName);

            const bool hasMotionLayer = params.activeGraphicsSettings.IsMotionVectorsEnabled()
                && mainRenderColorLayers == SR_SRSL_NS::SR_SRSL_MOTION_VECTORS_OUT_LOCATION;
            const uint8_t colorLayers = hasMotionLayer ? static_cast<uint8_t>(mainRenderColorLayers + 1) : mainRenderColorLayers;

            for (uint8_t i = 0; i < colorLayers; ++i) {
                pFrameBuffer->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));
            }

            pMainGroupPass = SR_UTILS_NS::StaticPointerCast<GroupPass>(pFrameBuffer);

            SR_UTILS_NS::Vector<ImageFormat> colorFormats;
            colorFormats.reserve(colorLayers);

            if (params.activeGraphicsSettings.hdr) {
                colorFormats.emplace_back(ImageFormat::B10G11R11_UFLOAT_PACK32);
            }
            else {
                colorFormats.emplace_back(ImageFormat::RGBA8_UNORM);
            }

            if (mainRenderColorLayers > 1) { /// coverage layer (r - покрытие, g - metallic, b - roughness), см. Common/gbuffer.srsl
                colorFormats.emplace_back(ImageFormat::RGBA8_UNORM);
            }

            if (mainRenderColorLayers > 2) { /// position layer
                colorFormats.emplace_back(ImageFormat::RGBA16_SFLOAT);
            }

            if (mainRenderColorLayers > 3) { /// normal layer (rgb - нормаль с normal map * покрытие)
                colorFormats.emplace_back(ImageFormat::RGBA8_UNORM);
            }

            if (hasMotionLayer) { /// motion layer (rg - вектор движения объекта * вес, b - вес), см. Common/gbuffer.srsl
                colorFormats.emplace_back(ImageFormat::RGBA16_SFLOAT);
            }

            FrameBufferController::Ptr pFrameBufferController = new FrameBufferController();
            pFrameBufferController->SetName(fboName);
            pFrameBufferController->SetColorFormats(colorFormats);

            if (params.pCameraParams) {
                if (params.pCameraParams->screenSize) {
                    pFrameBufferController->SetSize(params.pCameraParams->screenSize.value());
                    pFrameBufferController->SetDynamicResizing(false);
                }
                if (params.pCameraParams->multisampling && !params.pCameraParams->multisampling.value()) {
                    pFrameBufferController->SetSamples(1);
                }
            }
            /// Без post process это финальный SceneView: UI и гизмо в нём рисуются в полном разрешении.
            pFrameBufferController->SetPreScale(useOffscreenRender ? GetSceneScale(params) : GetCameraScale(params));
            if (useFSR) {
                pFrameBufferController->GetFeatures().depthShaderRead = true;
            }

            data.frameBuffers.emplace_back(pFrameBufferController);
        }
        else {
            SwapchainPass::Ptr pSwapchainPass = new SwapchainPass();
            pSwapchainPass->SetClearColor(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));
            pSwapchainPass->SetCustomName(params.sceneViewName);
            pMainGroupPass = SR_UTILS_NS::StaticPointerCast<GroupPass>(pSwapchainPass);
        }

        SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pMainGroupPass));

        if (useOffscreenRender) {
            AddLayers(*pMainGroupPass, technique, params, useOffscreenRender, false);

            /// Сразу за Offscreen: проходы эффектов вставляются за Offscreen и оказываются раньше сборки кадра
            const bool isSceneColorSeparate = IsSceneColorSeparate(params);
            SR_UTILS_NS::StringAtom postProcessSourceName = SCENE_COLOR_CONTROLLER_NAME;

            if (isSceneColorSeparate) {
                SceneColorPass::Ptr pSceneColorPass = new SceneColorPass();
                pSceneColorPass->SetCustomName(SCENE_COLOR_PASS_NAME);
                AddFrameBufferSampler(pSceneColorPass->GetSamplersData(), offscreenControllerName, 0, "colorMap");
                AddSceneFrameBufferPass(data, params, SCENE_COLOR_CONTROLLER_NAME, pSceneColorPass.StaticCast<BasePass>());
            }

            if (useFSR) {
                FrameBufferController::Ptr pOutputController = new FrameBufferController();
                pOutputController->SetName(UPSCALER_OUTPUT_CONTROLLER_NAME);
                pOutputController->SetColorFormats({ ImageFormat::RGBA16_SFLOAT });
                pOutputController->SetDepthEnabled(false);
                pOutputController->SetSamples(1);
                pOutputController->GetFeatures().colorStorage = true;
                if (params.pCameraParams && params.pCameraParams->screenSize) {
                    pOutputController->SetSize(params.pCameraParams->screenSize.value());
                    pOutputController->SetDynamicResizing(false);
                }
                pOutputController->SetPreScale(GetCameraScale(params));
                data.frameBuffers.emplace_back(pOutputController);

                UpscalerPass::Ptr pUpscalerPass = new UpscalerPass();
                pUpscalerPass->SetCustomName(UPSCALER_PASS_NAME);
                pUpscalerPass->colorFrameBuffer = SCENE_COLOR_CONTROLLER_NAME;
                pUpscalerPass->depthFrameBuffer = offscreenControllerName;
                pUpscalerPass->motionVectorsFrameBuffer = pMotionVectorsIntegration->motionVectorsControllerName;
                pUpscalerPass->outputFrameBuffer = UPSCALER_OUTPUT_CONTROLLER_NAME;
                SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(pUpscalerPass.StaticCast<BasePass>());

                postProcessSourceName = UPSCALER_OUTPUT_CONTROLLER_NAME;
            }

            /// Векторы движения и буфер полупрозрачных объектов TAA получает от их интеграций
            if (isSceneColorSeparate && !useFSR) {
                if (!pMotionVectorsIntegration) {
                    SR_WARN("RenderTechniquePresetIntegrationMainView::Integrate() : TAA without motion vectors integration, history is not reprojected!");
                }

                TemporalAAPass::Ptr pResolvePass = new TemporalAAPass();
                pResolvePass->stage = TemporalAAPassStage::Resolve;
                pResolvePass->SetCustomName(TAA_RESOLVE_PASS_NAME);
                AddFrameBufferSampler(pResolvePass->GetSamplersData(), SCENE_COLOR_CONTROLLER_NAME, 0, "sceneColorMap");
                AddFrameBufferSampler(pResolvePass->GetSamplersData(), TAA_HISTORY_CONTROLLER_NAME, 0, "historyMap");
                AddGBufferSamplers(pResolvePass->GetSamplersData(), offscreenControllerName, false);
                AddSceneFrameBufferPass(data, params, TAA_RESOLVE_CONTROLLER_NAME, pResolvePass.StaticCast<BasePass>());

                TemporalAAPass::Ptr pHistoryPass = new TemporalAAPass();
                pHistoryPass->stage = TemporalAAPassStage::CopyHistory;
                pHistoryPass->SetCustomName(TAA_HISTORY_PASS_NAME);
                AddFrameBufferSampler(pHistoryPass->GetSamplersData(), TAA_RESOLVE_CONTROLLER_NAME, 0, "taaResolveMap");
                AddSceneFrameBufferPass(data, params, TAA_HISTORY_CONTROLLER_NAME, pHistoryPass.StaticCast<BasePass>());

                postProcessSourceName = TAA_RESOLVE_CONTROLLER_NAME;
            }

            GroupPass::Ptr pPostProcessGroupPass;

            /// FXAA читает готовый кадр целиком, поэтому post process рисует в отдельный буфер до финального прохода с UI
            GroupPass::Ptr pPostProcessedPass;
            if (params.activeGraphicsSettings.GetEffectiveAntiAliasing() == AntiAliasing::FXAA) {
                FrameBufferController::Ptr pFrameBufferController = new FrameBufferController();
                pFrameBufferController->SetName(POST_PROCESSED_CONTROLLER_NAME);
                pFrameBufferController->SetColorFormats({ ImageFormat::RGBA8_UNORM });
                pFrameBufferController->SetDepthEnabled(false);
                pFrameBufferController->SetSamples(1);
                if (params.pCameraParams && params.pCameraParams->screenSize) {
                    pFrameBufferController->SetSize(params.pCameraParams->screenSize.value());
                    pFrameBufferController->SetDynamicResizing(false);
                }
                pFrameBufferController->SetPreScale(GetCameraScale(params));
                data.frameBuffers.emplace_back(pFrameBufferController);

                FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
                pFrameBufferPass->SetCustomName(POST_PROCESSED_CONTROLLER_NAME);
                pFrameBufferPass->SetFrameBufferName(POST_PROCESSED_CONTROLLER_NAME);
                pFrameBufferPass->GetFrameBufferPassData().SetClearDepth(SR_UTILS_NS::Optional<float_t>());
                pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));

                SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass));
                pPostProcessedPass = SR_UTILS_NS::StaticPointerCast<GroupPass>(pFrameBufferPass);
            }

            if (params.editor || params.offscreen) {
                FrameBufferController::Ptr pFrameBufferController = new FrameBufferController();
                pFrameBufferController->SetName(params.sceneViewName);
                if (params.pCameraParams) {
                    if (params.pCameraParams->screenSize) {
                        pFrameBufferController->SetSize(params.pCameraParams->screenSize.value());
                        pFrameBufferController->SetDynamicResizing(false);
                    }
                    if (params.pCameraParams->screenScale) {
                        pFrameBufferController->SetPreScale(params.pCameraParams->screenScale.value());
                    }
                    if (params.pCameraParams->multisampling && !params.pCameraParams->multisampling.value()) {
                        pFrameBufferController->SetSamples(1);
                    }
                }
                data.frameBuffers.emplace_back(pFrameBufferController);

                FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
                pFrameBufferPass->SetCustomName(params.sceneViewName);
                pFrameBufferPass->SetFrameBufferName(params.sceneViewName);
                pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));

                SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass));
                pPostProcessGroupPass = SR_UTILS_NS::StaticPointerCast<GroupPass>(pFrameBufferPass);
            }
            else {
                SwapchainPass::Ptr pSwapchainPass = new SwapchainPass();
                pSwapchainPass->SetClearColor(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));
                pSwapchainPass->SetCustomName(params.sceneViewName);

                SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pSwapchainPass));
                pPostProcessGroupPass = SR_UTILS_NS::StaticPointerCast<GroupPass>(pSwapchainPass);
            }

            PostProcessPass::Ptr pPostProcessPass = new PostProcessPass();
            if (defaultPostProcessPass) {
                defaultPostProcessPass->CloneTo(*pPostProcessPass);
            }

            if (auto&& pShadowIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationShadows>()) {
                SamplerData shadowSampler;
                shadowSampler.fboName = pShadowIntegration->shadowMapControllerName;
                shadowSampler.id = pShadowIntegration->shaderVariableName;
                shadowSampler.usageType = SamplerDataUsageType::FrameBufferDepth;
                pPostProcessPass->GetSamplersData().AddSampler(shadowSampler);
            }

            if (isSceneColorSeparate) {
                SamplerData sceneColorSampler;
                sceneColorSampler.fboName = postProcessSourceName;
                sceneColorSampler.index = 0;
                sceneColorSampler.usageType = SamplerDataUsageType::FrameBufferColor;
                sceneColorSampler.id = PostProcessPass::SCENE_COLOR_SAMPLER_NAME;
                pPostProcessPass->GetSamplersData().AddSampler(sceneColorSampler);
            }

            if (pPostProcessedPass) {
                pPostProcessedPass->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pPostProcessPass));

                FXAAPass::Ptr pFXAAPass = new FXAAPass();
                SamplerData colorSampler;
                colorSampler.fboName = POST_PROCESSED_CONTROLLER_NAME;
                colorSampler.index = 0;
                colorSampler.usageType = SamplerDataUsageType::FrameBufferColor;
                colorSampler.id = "colorMap";
                pFXAAPass->GetSamplersData().AddSampler(colorSampler);
                pPostProcessGroupPass->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFXAAPass));
            }
            else {
                pPostProcessGroupPass->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pPostProcessPass));
            }
            AddLayers(*pPostProcessGroupPass, technique, params, useOffscreenRender, true);
        }
        else {
            AddLayers(*pMainGroupPass, technique, params, useOffscreenRender, true);
        }
    }

    void RenderTechniquePresetIntegrationAutoExposure::Integrate(const Technique& technique, const Params& params) const {
        SR_TRACY_ZONE;

        if (!params.activeGraphicsSettings.autoExposure || !params.activeGraphicsSettings.hdr || !params.activeGraphicsSettings.postProcess) {
            return;
        }

        auto&& pMainViewIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationMainView>();
        if (!pMainViewIntegration) {
            SR_ERROR("RenderTechniquePresetIntegrationAutoExposure::Integrate() : failed to find main view integration for auto exposure integration!");
            return;
        }

        auto&& pMainGroup = SR_UTILS_NS::DynamicPointerCast<GroupPass>(technique.GetInternalData().pass);

        const int32_t index = pMainGroup->IndexOfPass(pMainViewIntegration->offscreenControllerName);
        if (index >= 0) {
            AutoExposurePass::Ptr pAutoExposurePass = new AutoExposurePass();
            SamplerData shadowSampler;
            shadowSampler.fboName = pMainViewIntegration->offscreenControllerName;
            shadowSampler.id = "hdrTexture";
            shadowSampler.usageType = SamplerDataUsageType::FrameBufferColor;
            pAutoExposurePass->GetSamplersData().AddSampler(shadowSampler);
            pMainGroup->InsertPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pAutoExposurePass), index + 1);

            if (auto&& pPostProcessPass = pMainGroup->FindPassAs<PostProcessPass>(PostProcessPass::GetClassStaticName())) {
                pPostProcessPass->AddSSBOUsageFromPass(AutoExposurePass::GetClassStaticName());
            }
            else {
                SR_ERROR("RenderTechniquePresetIntegrationAutoExposure::Integrate() : failed to find post process pass for auto exposure integration! \n\tController name: {}", pMainViewIntegration->offscreenControllerName);
            }
        }
        else {
            SRHalt("RenderTechniquePresetIntegrationAutoExposure::Integrate() : failed to find offscreen controller pass for auto exposure integration! \n\tController name: {}", pMainViewIntegration->offscreenControllerName);
        }
    }

    void RenderTechniquePresetIntegrationSSAO::Integrate(const Technique& technique, const Params& params) const {

        GroupPass::Ptr pMainGroupPass;

        auto&& data = technique.GetInternalData();

        if ((params.activeGraphicsSettings.SSAO == Quality::None) || !params.activeGraphicsSettings.postProcess) {
            return;
        }

        FrameBufferController::Ptr pFrameBufferController = new FrameBufferController();
        pFrameBufferController->SetName(m_SSAOname);
        pFrameBufferController->SetColorFormats({ ImageFormat::RGBA8_UNORM, ImageFormat::R32_SFLOAT });
        pFrameBufferController->SetDepthEnabled(false);
        pFrameBufferController->SetSamples(1);

        const Quality SSAOQuality = params.activeGraphicsSettings.SSAO;
        //if (SSAOQuality == Quality::None) {
        //    return;
        //}
        SSAOPreset SSAOpreset = params.pRenderSettings->GetSSAOResolutionPreset(SSAOQuality);

        if (params.pCameraParams) {
            if (params.pCameraParams->screenSize) {
                pFrameBufferController->SetSize(params.pCameraParams->screenSize.value());
                pFrameBufferController->SetDynamicResizing(false);
            }
            if (params.pCameraParams->multisampling && !params.pCameraParams->multisampling.value()) {
                pFrameBufferController->SetSamples(1);
            }
        }
        pFrameBufferController->SetPreScale(GetSceneScale(params) * SSAOpreset.preScale);


        data.frameBuffers.emplace_back(pFrameBufferController);

        auto&& pMainViewIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationMainView>();
        if (!pMainViewIntegration) {
            SR_ERROR("RenderTechniquePresetIntegrationAutoExposure::Integrate() : failed to find main view integration for auto exposure integration!");
            return;
        }

        auto&& pMainGroup = SR_UTILS_NS::DynamicPointerCast<GroupPass>(technique.GetInternalData().pass);

        const int32_t index = pMainGroup->IndexOfPass(pMainViewIntegration->offscreenControllerName);
        if (index >= 0) {
            SSAOPass::Ptr pSSAO = new SSAOPass();
            pSSAO->SetProjectionJitter(true);
            SamplerData ssaoSampler;

            ssaoSampler.fboName = pMainViewIntegration->offscreenControllerName;
            ssaoSampler.index = 1;
            ssaoSampler.usageType = SamplerDataUsageType::FrameBufferColor;
            ssaoSampler.id = "Coverage";
            pSSAO->GetSamplersData().AddSampler(ssaoSampler);

            ssaoSampler.fboName = pMainViewIntegration->offscreenControllerName;
            ssaoSampler.index = 2;
            ssaoSampler.id = "Position";
            pSSAO->GetSamplersData().AddSampler(ssaoSampler);

            ssaoSampler.fboName = pMainViewIntegration->offscreenControllerName;
            ssaoSampler.index = 3;
            ssaoSampler.id = "Normal";
            pSSAO->GetSamplersData().AddSampler(ssaoSampler);

            FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
            pFrameBufferPass->SetCustomName(m_SSAOname);
            pFrameBufferPass->SetFrameBufferName(m_SSAOname);
            pFrameBufferPass->GetFrameBufferPassData().SetClearDepth(SR_UTILS_NS::Optional<float_t>());
            pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
            pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(1e6f, 0.f, 0.f, 1.f));

            pFrameBufferPass->AddPass(pSSAO.StaticCast<BasePass>());
            pMainGroup->InsertPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass), index + 1);

            //SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass));
            //pPostProcessGroupPass = SR_UTILS_NS::StaticPointerCast<GroupPass>(pFrameBufferPass);
        }
        else {
            SRHalt("RenderTechniquePresetIntegrationSSAOPass::Integrate() : failed to find offscreen controller pass for auto exposure integration! \n\tController name: {}", pMainViewIntegration->offscreenControllerName);
        }

        //BlurPass
        pFrameBufferController = new FrameBufferController();
        pFrameBufferController->SetName(m_SSAOBlurname);
        pFrameBufferController->SetColorFormats({ ImageFormat::RGBA8_UNORM, ImageFormat::R32_SFLOAT });
        pFrameBufferController->SetDepthEnabled(false);
        pFrameBufferController->SetSamples(1);

        if (params.pCameraParams) {
            if (params.pCameraParams->screenSize) {
                pFrameBufferController->SetSize(params.pCameraParams->screenSize.value());
                pFrameBufferController->SetDynamicResizing(false);
            }
            if (params.pCameraParams->multisampling && !params.pCameraParams->multisampling.value()) {
                pFrameBufferController->SetSamples(1);
            }
        }
        pFrameBufferController->SetPreScale(GetSceneScale(params) * SSAOpreset.preScale);

        data.frameBuffers.emplace_back(pFrameBufferController);

        pMainViewIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationMainView>();
        if (!pMainViewIntegration) {
            SR_ERROR("RenderTechniquePresetIntegrationAutoExposure::Integrate() : failed to find main view integration for auto exposure integration!");
            return;
        }

        pMainGroup = SR_UTILS_NS::DynamicPointerCast<GroupPass>(technique.GetInternalData().pass);

        BlurPass::Ptr pBlur = new BlurPass();
        SamplerData blurSampler;

        blurSampler.fboName = m_SSAOname;
        blurSampler.index = 0;
        blurSampler.usageType = SamplerDataUsageType::FrameBufferColor;
        blurSampler.id = "image";
        pBlur->GetSamplersData().AddSampler(blurSampler);

        blurSampler.index = 1;
        blurSampler.id = "imageDepth";
        pBlur->GetSamplersData().AddSampler(blurSampler);

        FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
        pFrameBufferPass->SetCustomName(m_SSAOBlurname);
        pFrameBufferPass->SetFrameBufferName(m_SSAOBlurname);
        pFrameBufferPass->GetFrameBufferPassData().SetClearDepth(SR_UTILS_NS::Optional<float_t>());
        pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f));
        pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(1e6f, 0.f, 0.f, 1.f));

        pFrameBufferPass->AddPass(pBlur.StaticCast<BasePass>());
        pMainGroup->InsertPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass), index + 2);

        //SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass)->AddPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass));
        //pPostProcessGroupPass = SR_UTILS_NS::StaticPointerCast<GroupPass>(pFrameBufferPass);
        //if () {
        //    SRHalt("RenderTechniquePresetIntegrationSSAOPass::Integrate() : failed to find offscreen controller pass for auto exposure integration! \n\tController name: {}", pMainViewIntegration->offscreenControllerName);
        //}

        if (auto&& pPostProcessPass = FindSceneCompositePass(*pMainGroup)) {

            SamplerData finalSampler;

            finalSampler.fboName = m_SSAOBlurname;
            finalSampler.index = 0;
            finalSampler.usageType = SamplerDataUsageType::FrameBufferColor;
            finalSampler.id = "SSAO";
            pPostProcessPass->GetSamplersData().AddSampler(finalSampler);

            finalSampler.index = 1;
            finalSampler.id = "SSAODepth";
            pPostProcessPass->GetSamplersData().AddSampler(finalSampler);

            AddGBufferSamplers(pPostProcessPass->GetSamplersData(), pMainViewIntegration->offscreenControllerName, false);
        }
        else {
            SR_ERROR("RenderTechniquePresetIntegrationAutoExposure::Integrate() : failed to find post process pass for auto exposure integration! \n\tController name: {}", pMainViewIntegration->offscreenControllerName);
        }
    }

    static void AddPostProcessPositionSampler(PostProcessPass& postProcessPass, SR_UTILS_NS::StringAtom offscreenName) {
        /// позиции полного разрешения - для апсемпла с учетом глубины (без лесенки на границах объектов)
        AddGBufferSamplers(postProcessPass.GetSamplersData(), offscreenName, false);
    }

    static const SR_UTILS_NS::StringAtom VOLUMETRICS_CONTROLLER_NAME = "Volumetrics";
    static const SR_UTILS_NS::StringAtom VOLUMETRICS_PASS_NAME = "VolumetricsPass";

    static float_t GetVolumetricsPreScale(Quality quality) {
        switch (quality) {
            case Quality::Low: return 0.25f;
            case Quality::Medium: return 0.35f;
            case Quality::High: return 0.5f;
            default: return 0.75f;
        }
    }

    /// Облака и туман считаются одним проходом в общий буфер (VolumetricsPass): один луч, одно чтение дистанции
    /// и один апсемпл в post-process. Проход создает первая из интеграций, вторая его находит. Разрешение -
    /// по более высокому качеству из двух. nullptr - проход создать нельзя (ошибка уже выведена)
    static VolumetricsPass* EnsureVolumetricsPass(const FileRenderTechniquePresetResource& technique, const RenderTechniqueLoadParams& params,
        Quality quality, const char* integrationName
    ) {
        auto&& pMainViewIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationMainView>();
        if (!pMainViewIntegration) {
            SR_ERROR("{}::Integrate() : failed to find main view integration!", integrationName);
            return nullptr;
        }

        if (pMainViewIntegration->mainRenderColorLayers < 3) {
            SR_ERROR("{}::Integrate() : main view has no position layer!", integrationName);
            return nullptr;
        }

        auto&& data = technique.GetInternalData();
        auto&& pMainGroup = SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass);

        const SR_MATH_NS::FVector2 preScale = GetSceneScale(params) * GetVolumetricsPreScale(quality);

        if (auto&& pExisting = pMainGroup->FindPassAs<VolumetricsPass>(VOLUMETRICS_PASS_NAME)) {
            for (auto&& pController : data.frameBuffers) {
                if (pController && pController->GetName() == VOLUMETRICS_CONTROLLER_NAME) {
                    const SR_MATH_NS::FVector2 current = pController->GetPreScale();
                    pController->SetPreScale(SR_MATH_NS::FVector2(SR_MAX(current.x, preScale.x), SR_MAX(current.y, preScale.y)));
                    break;
                }
            }
            return pExisting;
        }

        FrameBufferController::Ptr pFrameBufferController = new FrameBufferController();
        pFrameBufferController->SetName(VOLUMETRICS_CONTROLLER_NAME);
        /// 0 - rgb рассеянный свет, a - пропускание; 1 - дистанция, для которой посчитан пиксель (апсемпл с учетом глубины)
        pFrameBufferController->SetColorFormats({ ImageFormat::RGBA16_SFLOAT, ImageFormat::R32_SFLOAT });
        pFrameBufferController->SetSamples(1);

        if (params.pCameraParams && params.pCameraParams->screenSize) {
            pFrameBufferController->SetSize(params.pCameraParams->screenSize.value());
            pFrameBufferController->SetDynamicResizing(false);
        }
        pFrameBufferController->SetPreScale(preScale);

        data.frameBuffers.emplace_back(pFrameBufferController);

        const int32_t index = EnsureSceneDistancePass(*pMainGroup, data, params, pMainViewIntegration->offscreenControllerName);
        if (index < 0) {
            SRHalt("{}::Integrate() : failed to find offscreen controller pass! Controller name: {}", integrationName, pMainViewIntegration->offscreenControllerName);
            return nullptr;
        }

        VolumetricsPass::Ptr pVolumetricsPass = new VolumetricsPass();
        pVolumetricsPass->SetCustomName(VOLUMETRICS_PASS_NAME);

        AddSceneDistanceSampler(pVolumetricsPass->GetSamplersData());

        FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
        pFrameBufferPass->SetCustomName(VOLUMETRICS_CONTROLLER_NAME);
        pFrameBufferPass->SetFrameBufferName(VOLUMETRICS_CONTROLLER_NAME);
        /// пропускание = 1, если эффектов нет
        pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));
        pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(1e6f, 0.f, 0.f, 1.f));
        pFrameBufferPass->AddPass(pVolumetricsPass.StaticCast<BasePass>());

        pMainGroup->InsertPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass), index + 1);

        if (auto&& pPostProcessPass = FindSceneCompositePass(*pMainGroup)) {
            SamplerData sampler;
            sampler.fboName = VOLUMETRICS_CONTROLLER_NAME;
            sampler.index = 0;
            sampler.usageType = SamplerDataUsageType::FrameBufferColor;
            sampler.id = "volumetricsMap";
            pPostProcessPass->GetSamplersData().AddSampler(sampler);

            sampler.index = 1;
            sampler.id = "volumetricsDepthMap";
            pPostProcessPass->GetSamplersData().AddSampler(sampler);

            AddPostProcessPositionSampler(*pPostProcessPass, pMainViewIntegration->offscreenControllerName);
        }
        else {
            SR_ERROR("{}::Integrate() : failed to find post process pass!", integrationName);
        }

        return pVolumetricsPass.Get();
    }

    void RenderTechniquePresetIntegrationVolumetricClouds::Integrate(const Technique& technique, const Params& params) const {
        SR_TRACY_ZONE;

        const Quality quality = params.activeGraphicsSettings.volumetricClouds;
        if (quality == Quality::None || !params.activeGraphicsSettings.postProcess) {
            return;
        }

        /// Что считать - решает шейдер по макросу SR_VOLUMETRIC_CLOUDS и компоненту VolumetricClouds на сцене
        SR_UNUSED_VARIABLE(EnsureVolumetricsPass(technique, params, quality, "RenderTechniquePresetIntegrationVolumetricClouds"));
    }

    void RenderTechniquePresetIntegrationVolumetricFog::Integrate(const Technique& technique, const Params& params) const {
        SR_TRACY_ZONE;

        const Quality quality = params.activeGraphicsSettings.volumetricFog;
        if (quality == Quality::None || !params.activeGraphicsSettings.postProcess) {
            return;
        }

        auto&& pVolumetricsPass = EnsureVolumetricsPass(technique, params, quality, "RenderTechniquePresetIntegrationVolumetricFog");
        if (!pVolumetricsPass) {
            return;
        }

        /// объемные лучи в тумане используют каскадные тени
        auto&& pShadowIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationShadows>();
        if (pShadowIntegration && params.activeGraphicsSettings.shadowsQuality != Quality::None) {
            SamplerData shadowSampler;
            shadowSampler.fboName = pShadowIntegration->shadowMapControllerName;
            shadowSampler.id = pShadowIntegration->shaderVariableName;
            shadowSampler.usageType = SamplerDataUsageType::FrameBufferDepth;
            pVolumetricsPass->GetSamplersData().AddSampler(shadowSampler);
            pVolumetricsPass->SetShadowPassName(pShadowIntegration->shadowMapControllerName);
        }
    }

    void RenderTechniquePresetIntegrationBloom::Integrate(const Technique& technique, const Params& params) const {
        SR_TRACY_ZONE;

        const Quality quality = params.activeGraphicsSettings.bloom;
        if (quality == Quality::None || !params.activeGraphicsSettings.postProcess || !params.activeGraphicsSettings.hdr) {
            return;
        }

        auto&& pMainViewIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationMainView>();
        if (!pMainViewIntegration) {
            SR_ERROR("RenderTechniquePresetIntegrationBloom::Integrate() : failed to find main view integration!");
            return;
        }

        auto&& data = technique.GetInternalData();
        auto&& pMainGroup = SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass);

        const int32_t offscreenIndex = pMainGroup->IndexOfPass(pMainViewIntegration->offscreenControllerName);
        if (offscreenIndex < 0) {
            SRHalt("RenderTechniquePresetIntegrationBloom::Integrate() : failed to find offscreen controller pass! Controller name: {}", pMainViewIntegration->offscreenControllerName);
            return;
        }

        const BloomPreset preset = params.pRenderSettings->GetBloomPreset(quality);
        const uint8_t mipCount = SR_MATH_NS::Clamp<uint8_t>(preset.mipCount, 2, 10);
        const ImageFormat format = preset.highPrecision ? ImageFormat::RGBA16_SFLOAT : ImageFormat::B10G11R11_UFLOAT_PACK32;

        /// порог считается по экспонированной яркости, поэтому цепочка идет после расчета экспозиции
        const int32_t autoExposureIndex = pMainGroup->IndexOfPass(AutoExposurePass::GetClassStaticName());
        const bool useAutoExposure = autoExposureIndex >= 0;
        int32_t insertIndex = SR_MATH_NS::Max(offscreenIndex, autoExposureIndex) + 1;

        auto&& addLevel = [&](SR_UTILS_NS::StringAtom name, float_t scale, const BloomPass::Ptr& pPass) {
            FrameBufferController::Ptr pController = new FrameBufferController();
            pController->SetName(name);
            pController->SetColorFormats({ format });
            pController->SetDepthEnabled(false);
            pController->SetSamples(1);

            if (params.pCameraParams && params.pCameraParams->screenSize) {
                pController->SetSize(params.pCameraParams->screenSize.value());
                pController->SetDynamicResizing(false);
            }
            pController->SetPreScale(GetSceneScale(params) * scale);

            data.frameBuffers.emplace_back(pController);

            pPass->highQuality = preset.highQualityFilter;
            pPass->threshold = threshold;
            pPass->knee = knee;
            pPass->clampMax = clampMax;
            pPass->scatter = scatter;
            pPass->SetCustomName(SR_UTILS_NS::StringAtom(SR_UTILS_NS::String(name) + "Pass"));

            FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
            pFrameBufferPass->SetCustomName(name);
            pFrameBufferPass->SetFrameBufferName(name);
            pFrameBufferPass->GetFrameBufferPassData().SetClearDepth(SR_UTILS_NS::Optional<float_t>());
            pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 1.f));
            pFrameBufferPass->AddPass(pPass.StaticCast<BasePass>());

            pMainGroup->InsertPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass), static_cast<uint32_t>(insertIndex));
            ++insertIndex;
        };

        auto&& addSampler = [](BloomPass& pass, SR_UTILS_NS::StringAtom fboName, SR_UTILS_NS::StringAtom id) {
            SamplerData sampler;
            sampler.fboName = fboName;
            sampler.index = 0;
            sampler.usageType = SamplerDataUsageType::FrameBufferColor;
            sampler.id = id;
            pass.GetSamplersData().AddSampler(sampler);
        };

        auto&& mipName = [this](uint32_t i) { return SR_UTILS_NS::StringAtom(SR_FORMAT("{}Mip{}", bloomControllerName, i)); };
        auto&& upName = [this](uint32_t i) { return SR_UTILS_NS::StringAtom(SR_FORMAT("{}Up{}", bloomControllerName, i)); };
        auto&& levelScale = [&preset](uint32_t i) { return preset.preScale / static_cast<float_t>(1u << i); };

        /// вниз: mip0 = prefilter(offscreen), mipN = downsample(mipN-1)
        for (uint32_t i = 0; i < mipCount; ++i) {
            BloomPass::Ptr pPass = new BloomPass();
            if (i == 0) {
                pPass->stage = BloomPassStage::Prefilter;
                addSampler(*pPass, pMainViewIntegration->offscreenControllerName, "bloomSource");
                if (useAutoExposure) {
                    pPass->AddSSBOUsageFromPass(AutoExposurePass::GetClassStaticName());
                }
            }
            else {
                pPass->stage = BloomPassStage::Downsample;
                addSampler(*pPass, mipName(i - 1), "bloomSource");
            }
            addLevel(mipName(i), levelScale(i), pPass);
        }

        /// вверх: upN = mix(mipN, upsample(upN+1), scatter), для предпоследнего уровня источник - самый нижний mip
        for (int32_t i = static_cast<int32_t>(mipCount) - 2; i >= 0; --i) {
            const auto level = static_cast<uint32_t>(i);

            BloomPass::Ptr pPass = new BloomPass();
            pPass->stage = BloomPassStage::Upsample;
            addSampler(*pPass, level + 2 == mipCount ? mipName(level + 1) : upName(level + 1), "bloomLow");
            addSampler(*pPass, mipName(level), "bloomHigh");
            addLevel(upName(level), levelScale(level), pPass);
        }

        if (auto&& pPostProcessPass = pMainGroup->FindPassAs<PostProcessPass>(PostProcessPass::GetClassStaticName())) {
            SamplerData bloomSampler;
            bloomSampler.fboName = upName(0);
            bloomSampler.index = 0;
            bloomSampler.usageType = SamplerDataUsageType::FrameBufferColor;
            bloomSampler.id = shaderVariableName;
            pPostProcessPass->GetSamplersData().AddSampler(bloomSampler);
        }
        else {
            SR_ERROR("RenderTechniquePresetIntegrationBloom::Integrate() : failed to find post process pass!");
        }
    }

    void RenderTechniquePresetIntegrationSSR::Integrate(const Technique& technique, const Params& params) const {
        SR_TRACY_ZONE;

        const Quality quality = params.activeGraphicsSettings.SSR;
        if (quality == Quality::None || !params.activeGraphicsSettings.postProcess) {
            return;
        }

        auto&& pMainViewIntegration = technique.FindIntegration<RenderTechniquePresetIntegrationMainView>();
        if (!pMainViewIntegration) {
            SR_ERROR("RenderTechniquePresetIntegrationSSR::Integrate() : failed to find main view integration!");
            return;
        }

        if (pMainViewIntegration->mainRenderColorLayers < 4) {
            SR_ERROR("RenderTechniquePresetIntegrationSSR::Integrate() : main view has no normal layer!");
            return;
        }

        auto&& data = technique.GetInternalData();
        auto&& pMainGroup = SR_UTILS_NS::DynamicPointerCast<GroupPass>(data.pass);

        const int32_t offscreenIndex = pMainGroup->IndexOfPass(pMainViewIntegration->offscreenControllerName);
        if (offscreenIndex < 0) {
            SRHalt("RenderTechniquePresetIntegrationSSR::Integrate() : failed to find offscreen controller pass! Controller name: {}", pMainViewIntegration->offscreenControllerName);
            return;
        }

        const SSRPreset preset = params.pRenderSettings->GetSSRPreset(quality);
        const SR_UTILS_NS::StringAtom offscreenName = pMainViewIntegration->offscreenControllerName;
        int32_t insertIndex = EnsureSceneDistancePass(*pMainGroup, data, params, offscreenName) + 1;

        auto&& addSampler = [](SSRPass& pass, SR_UTILS_NS::StringAtom fboName, uint64_t index, SR_UTILS_NS::StringAtom id) {
            SamplerData sampler;
            sampler.fboName = fboName;
            sampler.index = index;
            sampler.usageType = SamplerDataUsageType::FrameBufferColor;
            sampler.id = id;
            pass.GetSamplersData().AddSampler(sampler);
        };

        auto&& addStage = [&](SR_UTILS_NS::StringAtom name, const SSRPass::Ptr& pPass) {
            FrameBufferController::Ptr pController = new FrameBufferController();
            pController->SetName(name);
            /// 0 - отражения, 1 - дистанция, для которой посчитан пиксель (для апсемпла с учетом глубины)
            pController->SetColorFormats({ ImageFormat::RGBA16_SFLOAT, ImageFormat::R32_SFLOAT });
            pController->SetDepthEnabled(false);
            pController->SetSamples(1);

            if (params.pCameraParams && params.pCameraParams->screenSize) {
                pController->SetSize(params.pCameraParams->screenSize.value());
                pController->SetDynamicResizing(false);
            }
            pController->SetPreScale(GetSceneScale(params) * preset.preScale);

            data.frameBuffers.emplace_back(pController);

            pPass->maxSteps = preset.maxSteps;
            pPass->refineSteps = preset.refineSteps;
            pPass->maxDistance = preset.maxDistance;
            pPass->thickness = thickness;
            pPass->maxRoughness = maxRoughness;
            pPass->edgeFade = edgeFade;
            pPass->blurRadius = blurRadius;
            pPass->SetCustomName(SR_UTILS_NS::StringAtom(SR_UTILS_NS::String(name) + "Pass"));
            pPass->SetProjectionJitter(true);

            AddGBufferSamplers(pPass->GetSamplersData(), offscreenName, true);

            FrameBufferPass::Ptr pFrameBufferPass = new FrameBufferPass();
            pFrameBufferPass->SetCustomName(name);
            pFrameBufferPass->SetFrameBufferName(name);
            pFrameBufferPass->GetFrameBufferPassData().SetClearDepth(SR_UTILS_NS::Optional<float_t>());
            pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(0.f, 0.f, 0.f, 0.f));
            pFrameBufferPass->GetFrameBufferPassData().GetClearColors().emplace_back(SR_MATH_NS::FColor(1e6f, 0.f, 0.f, 1.f));
            pFrameBufferPass->AddPass(pPass.StaticCast<BasePass>());

            pMainGroup->InsertPass(SR_UTILS_NS::StaticPointerCast<BasePass>(pFrameBufferPass), static_cast<uint32_t>(insertIndex));
            ++insertIndex;
        };

        SSRPass::Ptr pTracePass = new SSRPass();
        pTracePass->stage = SSRPassStage::Trace;
        addSampler(*pTracePass, offscreenName, 0, "sceneColor");
        AddSceneDistanceSampler(pTracePass->GetSamplersData());
        addStage(traceControllerName, pTracePass);

        SR_UTILS_NS::StringAtom resultName = traceControllerName;
        if (preset.resolve) {
            SSRPass::Ptr pResolvePass = new SSRPass();
            pResolvePass->stage = SSRPassStage::Resolve;
            addSampler(*pResolvePass, traceControllerName, 0, "ssrTrace");
            addSampler(*pResolvePass, traceControllerName, 1, "ssrTraceDepth");
            addStage(resolveControllerName, pResolvePass);
            resultName = resolveControllerName;
        }

        if (auto&& pPostProcessPass = FindSceneCompositePass(*pMainGroup)) {
            SamplerData ssrSampler;
            ssrSampler.fboName = resultName;
            ssrSampler.index = 0;
            ssrSampler.usageType = SamplerDataUsageType::FrameBufferColor;
            ssrSampler.id = shaderVariableName;
            pPostProcessPass->GetSamplersData().AddSampler(ssrSampler);

            ssrSampler.index = 1;
            ssrSampler.id = "ssrDepthMap";
            pPostProcessPass->GetSamplersData().AddSampler(ssrSampler);

            AddGBufferSamplers(pPostProcessPass->GetSamplersData(), offscreenName, true);
        }
        else {
            SR_ERROR("RenderTechniquePresetIntegrationSSR::Integrate() : failed to find post process pass!");
        }
    }
}
