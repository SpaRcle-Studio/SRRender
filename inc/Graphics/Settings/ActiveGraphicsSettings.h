//
// Created by Monika on 09.02.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ACTIVE_GRAPHICS_SETTINGS_H
#define SR_ENGINE_GRAPHICS_ACTIVE_GRAPHICS_SETTINGS_H

#include <Graphics/Utils/CameraRenderParameters.h>

#include <Utils/Serialization/Serializable.h>
#include <Utils/FileSystem/Path.h>
#include <Utils/Types/Optional.h>
#include <Utils/Common/Enumerations.h>

namespace SR_GRAPH_NS {
    /// Сглаживание постобработкой (не MSAA); любое, кроме None, работает только с post process
    SR_ENUM_NS_CLASS_T(AntiAliasing, uint8_t,
        None,
        FXAA,
        TAA,
        FSR
    );

    struct SR_GRAPHICS_DLL_API ActiveGraphicsSettings : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ActiveGraphicsSettings() = default;

        bool operator==(const ActiveGraphicsSettings& lrs) const {
            return vsync == lrs.vsync && MSAA == lrs.MSAA && antiAliasing == lrs.antiAliasing && depthPrepass == lrs.depthPrepass && swapchainImages == lrs.swapchainImages
                   && framerateLimit.has_value() == lrs.framerateLimit.has_value()
                   && (!framerateLimit.has_value() || framerateLimit.value() == lrs.framerateLimit.value())
                   && instancing == lrs.instancing
                   && shadowsInstancing == lrs.shadowsInstancing
                   && postProcess == lrs.postProcess
                   && hdr == lrs.hdr
                   && autoExposure == lrs.autoExposure
                   && sRGB == lrs.sRGB
                   && shadowsQuality == lrs.shadowsQuality
                   && colorBufferQuality == lrs.colorBufferQuality
                   && SSAO == lrs.SSAO
                   && volumetricClouds == lrs.volumetricClouds
                   && volumetricFog == lrs.volumetricFog
                   && bloom == lrs.bloom
                   && SSR == lrs.SSR
                   && motionVectors == lrs.motionVectors
                   && SR_EQUALS(renderScale, lrs.renderScale);
        }

        bool operator!=(const ActiveGraphicsSettings& lrs) const {
            return !(*this == lrs);
        }

        /// Без post process сглаживание постобработкой не работает: вместо него при незаданном MSAA берётся 4x.
        SR_NODISCARD uint8_t GetEffectiveMSAA() const noexcept {
            if (antiAliasing != AntiAliasing::None && !postProcess && MSAA <= 1) {
                return 4;
            }
            return MSAA;
        }

        SR_NODISCARD AntiAliasing GetEffectiveAntiAliasing() const noexcept {
            return postProcess ? antiAliasing : AntiAliasing::None;
        }

        SR_NODISCARD bool IsTemporalAntiAliasing() const noexcept {
            const AntiAliasing effective = GetEffectiveAntiAliasing();
            return effective == AntiAliasing::TAA || effective == AntiAliasing::FSR;
        }

        SR_NODISCARD bool IsProjectionJitterEnabled() const noexcept {
            return IsTemporalAntiAliasing();
        }

        /// Временному сглаживанию векторы движения нужны и без галочки motionVectors
        SR_NODISCARD bool IsMotionVectorsEnabled() const noexcept {
            return postProcess && (motionVectors || IsTemporalAntiAliasing());
        }

        void CorrectByCameraRenderParameters(const CameraRenderParameters& parameters) {
            if (parameters.postProcess.has_value()) {
                postProcess = parameters.postProcess.value();
            }
            if (parameters.hdr.has_value()) {
                hdr = parameters.hdr.value();
            }
            if (parameters.autoExposure.has_value()) {
                autoExposure = parameters.autoExposure.value();
            }
            if (parameters.shadowsQuality.has_value()) {
                shadowsQuality = parameters.shadowsQuality.value();
            }
            if (parameters.colorBufferQuality.has_value()) {
                colorBufferQuality = parameters.colorBufferQuality.value();
            }
            if (parameters.SSAO.has_value()) {
                SSAO = parameters.SSAO.value();
            }
            if (parameters.bloom.has_value()) {
                bloom = parameters.bloom.value();
            }
            if (parameters.SSR.has_value()) {
                SSR = parameters.SSR.value();
            }
        }

        /// @property
        bool vsync = true;
        /// @property
        SR_UTILS_NS::Optional<uint32_t> framerateLimit;
        /// @property
        uint8_t MSAA = 1;
        /// @property @tooltip(Сглаживание постобработкой: FXAA - по готовому кадру, дешевле MSAA, слегка размывает текстуры; TAA - накопление кадров со сдвигом проекции по векторам движения; FSR - AMD FSR, накопление с апскейлом из renderScale до разрешения окна, только Vulkan на Windows, при первом включении скачивает DLL AMD (~36 МБ), до загрузки и при MSAA больше 1 работает TAA. Без post process не действует, и при MSAA 1 используется MSAA 4x)
        AntiAliasing antiAliasing = AntiAliasing::FXAA;
        /// @property @tooltip(Предварительный проход глубины для листвы с альфа-тестом: каждый её пиксель освещается один раз. Только с post process)
        bool depthPrepass = true;
        /// @property
        uint16_t swapchainImages = 3;
        /// @property
        bool instancing = true;
        /// @property
        bool shadowsInstancing = true;
        /// @property
        bool postProcess = true;
        /// @property
        bool hdr = true;
        /// @property
        bool autoExposure = true;
        /// @property
        bool sRGB = true;
        /// @property
        bool textureCompression = false;
        /// @property
        bool textureCaching = false;
        /// @property
        Quality SSAO = Quality::High;
        /// @property
        Quality shadowsQuality = Quality::High;
        /// @property
        Quality colorBufferQuality = Quality::High;
        /// @property
        Quality volumetricClouds = Quality::High;
        /// @property
        Quality volumetricFog = Quality::High;
        /// @property
        Quality bloom = Quality::High;
        /// @property
        Quality SSR = Quality::None;
        /// @property @tooltip(Буфер векторов движения сцены для временных эффектов и апскейлеров. Свой вектор пишут стандартные материалы (и со скелетом), волосы и трава, остальные получают вектор камеры. Только с post process)
        bool motionVectors = false;
        /// @property @drag(0.01f) @range(0.25f, 1.f) @tooltip(Доля разрешения окна для 3D-сцены; интерфейс остаётся в полном разрешении. Действует только с post process)
        float_t renderScale = 1.f;
    };
}

#endif //SR_ENGINE_GRAPHICS_ACTIVE_GRAPHICS_SETTINGS_H
