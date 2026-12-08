//
// Created by Monika on 31.08.2025.
//

#ifndef SR_ENGINE_GRAPHICS_RENDER_SETTINGS_H
#define SR_ENGINE_GRAPHICS_RENDER_SETTINGS_H

#include <Graphics/Pipeline/ShaderUtils.h>
#include <Graphics/SRSL/ShaderVariables.h>
#include <Graphics/Settings/Quality.h>
#include <Graphics/Settings/ActiveGraphicsSettings.h>

#include <Utils/Resources/Asset.h>
#include <Utils/Platform/PlatformType.h>

namespace SR_GRAPH_NS {
    template<typename K, typename V> const V& FindSuitableQuality(Quality quality, const SR_UTILS_NS::Map<K, V>& presets, bool findLowerFirst = false) {
        if (auto&& pIt = presets.find(quality); pIt != presets.end()) {
            return pIt->second;
        }

        auto pAboveIt = presets.upper_bound(quality);
        auto tryLower = [&]() -> const V* { return (pAboveIt != presets.begin()) ? &pAboveIt.prev()->second : nullptr; };
        auto tryUpper = [&]() -> const V* { return (pAboveIt != presets.end()) ? &pAboveIt->second : nullptr; };

        if (findLowerFirst) {
            if (auto p = tryLower()) return *p;
            if (auto p = tryUpper()) return *p;
        }
        else {
            if (auto p = tryUpper()) return *p;
            if (auto p = tryLower()) return *p;
        }

        static V defaultValue{};
        return defaultValue;
    }

    struct ShadowQualityPreset : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        bool instancing = true;
        /// @property
        bool sphericalCascadeSelection = true;
        /// @property
        uint32_t shadowMapResolution = 4096;
        /// @property
        uint8_t cascadesCount = 4;
        /// @property
        uint8_t frustumCount = 2;
        /// @property
        float_t oneMeterUnit = 0.1f;
        /// @property
        float_t maxShadowDistance = 500.f;
        /// @property
        float_t split1 = 25.f;
        /// @property
        float_t split2 = 75.f;
        /// @property
        float_t split3 = 150.f;
        /// @property @tooltip(Resolution of one shadow map of a spot light or one face of a point light)
        uint32_t localShadowMapResolution = 1024;
        /// @property @tooltip(Max point and spot lights with shadows at the same time, 0 - no local shadows)
        uint8_t localShadowLights = 4;
        /// @property @tooltip(Shadow map layers for local lights: spot light takes 1, point light 6. Up to 16)
        uint8_t localShadowLayers = 12;

    };

    struct SSAOPreset : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        float_t preScale = 1.f;
        /// @property
        uint32_t sampleCount = 64;

    };

    struct BloomPreset : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        float_t preScale = 0.5f;
        /// @property
        uint8_t mipCount = 6;
        /// @property
        bool highQualityFilter = true;
        /// @property
        bool highPrecision = false;

    };

    struct SSRPreset : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        float_t preScale = 0.5f;
        /// @property
        uint32_t maxSteps = 48;
        /// @property
        uint32_t refineSteps = 5;
        /// @property
        float_t maxDistance = 100.f;
        /// @property
        bool resolve = true;

    };

    struct RenderSettingsPreset : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property
        SR_UTILS_NS::StringAtom name;
        /// @property
        SR_UTILS_NS::Set<SR_UTILS_NS::StringAtom> shaderDefines;
        /// @property
        /// @customArgs(pick: enabled, filter name: Render Techniques, relative: resources)
        /// @customArg(filter value: srtech,srptech)
        SR_UTILS_NS::Path mainCameraRenderTechnique;
        /// @property
        /// @customArgs(pick: enabled, filter name: Render Techniques, relative: resources)
        /// @customArg(filter value: srtech,srptech)
        SR_UTILS_NS::Path editorCameraRenderTechnique;

        bool operator==(const RenderSettingsPreset& other) const noexcept {
            return name == other.name && shaderDefines == other.shaderDefines &&
                mainCameraRenderTechnique == other.mainCameraRenderTechnique &&
                editorCameraRenderTechnique == other.editorCameraRenderTechnique;
        }

        bool operator!=(const RenderSettingsPreset& other) const noexcept {
            return !(*this == other);
        }
    };

    class DefaultPlatformGraphicsSettings : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    public:
        SR_NODISCARD bool operator==(const DefaultPlatformGraphicsSettings& other) const noexcept {
            return platform == other.platform && graphics == other.graphics;
        }
        SR_NODISCARD bool operator!=(const DefaultPlatformGraphicsSettings& other) const noexcept {
            return !(*this == other);
        }

    public:
        /// @property
        SR_UTILS_NS::Optional<SR_UTILS_NS::PlatformType> platform;
        /// @property
        ActiveGraphicsSettings graphics;
    };

    class RenderSettings : public SR_UTILS_NS::Asset {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<RenderSettings>;

    public:
        SR_NODISCARD const RenderSettingsPreset& GetPreset(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD const ShadowQualityPreset& GetShadowQualityPreset(Quality quality) const;
        SR_NODISCARD float_t GetColorBufferResolutionCoefficient(Quality quality) const;
        SR_NODISCARD const SSAOPreset& GetSSAOResolutionPreset(Quality quality) const;
        SR_NODISCARD BloomPreset GetBloomPreset(Quality quality) const;
        SR_NODISCARD SSRPreset GetSSRPreset(Quality quality) const;
        SR_NODISCARD const ActiveGraphicsSettings& GetDefaultGraphicsSettings() const;

    public:
        /// @property
        SR_UTILS_NS::StringAtom appName = "SpaRcle Engine";
        /// @property
        SR_UTILS_NS::StringAtom engineName = "SREngine";
        /// @property
        /// @customArgs(pick: enabled, filter name: Render Techniques, relative: resources)
        /// @customArg(filter value: srtech,srptech)
        SR_UTILS_NS::Path overlayRenderTechnique = "Editor/Render/Overlay.srtech";
        /// @property
        /// @customArgs(pick: enabled, filter name: Shader, relative: resources)
        /// @customArg(filter value: srsl)
        SR_UTILS_NS::Path defaultShader = "Engine/Shaders/standard.srsl";
        /// @property
        /// @customArgs(pick: enabled, filter name: Material, relative: resources)
        /// @customArg(filter value: mat)
        SR_UTILS_NS::Path defaultMaterial = "Engine/Materials/default.mat";
        /// @property
        SR_UTILS_NS::StringAtom editorSceneImageName = "SceneView";
        /// @property @tooltip(Reverse-Z with infinite far plane for big worlds. Camera far becomes culling distance only. Applied on restart)
        bool reverseDepth = false;

        /// @property
        SR_UTILS_NS::Vector<RenderSettingsPreset> presets;
        /// @property
        RenderSettingsPreset defaultPreset;

        /// @property
        SR_UTILS_NS::Map<Quality, ShadowQualityPreset> shadowQualityPresets;
        /// @property
        SR_UTILS_NS::Map<Quality, float_t> colorBufferQualityPresets;
        /// @property
        SR_UTILS_NS::Map<Quality, SSAOPreset> SSAOQualityPresets;
        /// @property
        SR_UTILS_NS::Map<Quality, BloomPreset> bloomQualityPresets;
        /// @property
        SR_UTILS_NS::Map<Quality, SSRPreset> SSRQualityPresets;

        /// @property
        SR_UTILS_NS::Vector<DefaultPlatformGraphicsSettings> defaultPlatformGraphicsSettings;

    };
}

#endif //SR_ENGINE_GRAPHICS_RENDER_SETTINGS_H
