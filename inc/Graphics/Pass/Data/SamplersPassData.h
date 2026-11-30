//
// Created by Monika on 07.05.2024.
//

#ifndef SR_ENGINE_GRAPHICS_I_SAMPLERS_PASS_H
#define SR_ENGINE_GRAPHICS_I_SAMPLERS_PASS_H

#include <Graphics/Types/Texture.h>
#include <Graphics/Pipeline/ShaderUtils.h>

#include <Utils/Types/StringAtom.h>

namespace SR_GRAPH_NS {
    class IRenderTechnique;

    SR_ENUM_NS_CLASS_T(SamplerDataUsageType, uint8_t,
        Texture,
        FrameBufferDepth,
        FrameBufferColor
    );

    struct SR_GRAPHICS_DLL_API SamplerData : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        SamplerData() = default;
        ~SamplerData() override;

        SamplerData(SamplerData&& other) noexcept;
        SamplerData(const SamplerData& other);
        SamplerData& operator=(SamplerData&& other) noexcept;
        SamplerData& operator=(const SamplerData& other);

        bool operator==(const SamplerData& other) const noexcept {
            return id == other.id && usageType == other.usageType && fboName == other.fboName &&
                global == other.global && index == other.index && texturePath == other.texturePath;
        }

        bool operator!=(const SamplerData& other) const noexcept { return !(*this == other); }

        void OnPostLoad() override;

        SR_NODISCARD uint32_t GetTextureId(uint8_t frame) const noexcept;

        std::vector<uint32_t> textureId;
        SR_HTYPES_NS::SharedPtr<SR_GTYPES_NS::Texture> pTexture;

        SR_NODISCARD bool IsFrameBufferUsage() const noexcept {
            return usageType == SamplerDataUsageType::FrameBufferColor || usageType == SamplerDataUsageType::FrameBufferDepth;
        }

        SR_NODISCARD bool IsTextureUsage() const noexcept { return usageType == SamplerDataUsageType::Texture; }
        SR_NODISCARD bool IsFrameBufferColorUsage() const noexcept { return usageType == SamplerDataUsageType::FrameBufferColor; }
        SR_NODISCARD bool IsFrameBufferDepthUsage() const noexcept { return usageType == SamplerDataUsageType::FrameBufferDepth; }

        /// @property
        SR_UTILS_NS::StringAtom id;
        /// @property
        SamplerDataUsageType usageType = SamplerDataUsageType::Texture;

        /// @property
        /// @condition(This.IsFrameBufferUsage())
        SR_UTILS_NS::StringAtom fboName;
        /// @property
        /// @condition(This.IsFrameBufferUsage())
        bool global = false;
        /// @property
        /// @condition(This.IsFrameBufferColorUsage())
        uint64_t index = 0;

        /// @property
        /// @condition(This.IsTextureUsage())
        SR_UTILS_NS::Path texturePath;
    };

    class SR_GRAPHICS_DLL_API SamplersPassData final : public SR_UTILS_NS::Serializable {
        SR_CLASS()
    public:
        ~SamplersPassData() override;

    public:
        void UseSamplers(SR_GTYPES_NS::Shader* pShader);

        SR_NODISCARD bool HasSamplers() const noexcept { return !m_samplers.empty(); }
        SR_NODISCARD bool HasSampler(SR_UTILS_NS::StringAtom id) const noexcept {
            for (auto&& sampler : m_samplers) {
                if (sampler.id == id) {
                    return true;
                }
            }
            return false;
        }
        SR_NODISCARD bool IsSamplersDirty() const noexcept { return m_dirtySamplers; }
        /// Растёт при каждой подготовке устаревших сэмплеров (пересоздание кадровых буферов). Дескрипторы, в которые
        /// сэмплеры уже записаны, сами не обновляются — их владельцы должны перепривязать их
        SR_NODISCARD uint64_t GetTexturesRevision() const noexcept { return m_texturesRevision; }

        void MarkSamplersDirty() { m_dirtySamplers = true; }
        bool PrepareSamplers();
        void SetRenderTechnique(IRenderTechnique* pTechnique) { m_pTechnique = pTechnique; }

        void AddSampler(const SamplerData& data) { m_samplers.emplace_back(data); MarkSamplersDirty(); }
        void ForEachSampler(const SR_HTYPES_NS::Function<void(const int32_t&)>& fun) const;

    private:
        /// @property
        SR_UTILS_NS::Vector<SamplerData> m_samplers;

    private:
        bool m_dirtySamplers = true;
        uint64_t m_texturesRevision = 0;
        IRenderTechnique* m_pTechnique = nullptr;

    };
}

#endif //SR_ENGINE_GRAPHICS_I_SAMPLERS_PASS_H
