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

    /// Доля разрешения вывода, в которой рисуется сцена под апскейлером; Custom - renderScale
    SR_ENUM_NS_CLASS_T(UpscalerQuality, uint8_t,
        NativeAA,
        Quality,
        Balanced,
        Performance,
        UltraPerformance,
        Custom
    );

    /// Недоступная на устройстве версия заменяется новейшей доступной
    SR_ENUM_NS_CLASS_T(UpscalerVersion, uint8_t,
        Auto,
        FSR4,
        FSR3,
        FSR2
    );

    /// Unavailable - нет в сборке или отказал на этом устройстве до перезапуска; Idle - ещё не запрошен
    SR_ENUM_NS_CLASS_T(UpscalerState, uint8_t,
        Unavailable,
        Idle,
        Loading,
        Ready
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
                   && SR_EQUALS(renderScale, lrs.renderScale)
                   && upscalerQuality == lrs.upscalerQuality
                   && upscalerVersion == lrs.upscalerVersion;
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

        /// Без работающего апскейлера - renderScale
        SR_NODISCARD float_t GetRenderScale(bool isUpscalerActive) const noexcept {
            if (!isUpscalerActive) {
                return renderScale;
            }

            switch (upscalerQuality) {
                case UpscalerQuality::NativeAA: return 1.f;
                case UpscalerQuality::Quality: return 1.f / 1.5f;
                case UpscalerQuality::Balanced: return 1.f / 1.7f;
                case UpscalerQuality::Performance: return 1.f / 2.f;
                case UpscalerQuality::UltraPerformance: return 1.f / 3.f;
                default:
                    return renderScale;
            }
        }

        /// 0 - новейшая доступная
        SR_NODISCARD uint8_t GetUpscalerMajorVersion() const noexcept {
            switch (upscalerVersion) {
                case UpscalerVersion::FSR4: return 4;
                case UpscalerVersion::FSR3: return 3;
                case UpscalerVersion::FSR2: return 2;
                default:
                    return 0;
            }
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
        /// @property @tooltip(Сглаживание постобработкой: FXAA - по готовому кадру, дешевле MSAA, слегка размывает текстуры; TAA - накопление кадров со сдвигом проекции по векторам движения; FSR - AMD FSR с апскейлом из разрешения upscalerQuality, только Vulkan на Windows, библиотека AMD скачивается при первом включении; до загрузки, с MSAA и там, где FSR не работает, - TAA. Без post process не действует, и при MSAA 1 используется MSAA 4x)
        AntiAliasing antiAliasing = AntiAliasing::FXAA;
        /// @property @tooltip(Разрешение сцены под апскейлером: NativeAA - разрешение окна, Quality - 67%, Balanced - 59%, Performance - 50%, UltraPerformance - 33%, Custom - renderScale)
        UpscalerQuality upscalerQuality = UpscalerQuality::Quality;
        /// @property @tooltip(Версия FSR: Auto - новейшая; недоступная на устройстве заменяется новейшей доступной)
        UpscalerVersion upscalerVersion = UpscalerVersion::Auto;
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
        /// @property @drag(0.01f) @range(0.25f, 1.f) @tooltip(Доля разрешения окна для 3D-сцены; интерфейс остаётся в полном разрешении. Действует только с post process, под работающим апскейлером - только при upscalerQuality Custom)
        float_t renderScale = 1.f;
    };
}

#endif //SR_ENGINE_GRAPHICS_ACTIVE_GRAPHICS_SETTINGS_H
