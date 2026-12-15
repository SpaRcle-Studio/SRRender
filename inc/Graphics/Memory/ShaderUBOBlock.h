//
// Created by Monika on 11.07.2022.
//

#ifndef SR_ENGINE_SHADERUBOBLOCK_H
#define SR_ENGINE_SHADERUBOBLOCK_H

#include <Graphics/Loaders/ShaderProperties.h>
#include <Utils/Types/Map.h>
#include <Graphics/Pipeline/ShaderUtils.h>

namespace SR_GRAPH_NS {
    class ShaderCache;
}

namespace SR_GRAPH_NS::Types {
    class Shader;
}

namespace SR_GRAPH_NS::Memory {
    class ShaderUBOBlock : public SR_UTILS_NS::NonCopyable {
        using Super = SR_UTILS_NS::NonCopyable;
        friend class SR_GRAPH_NS::Types::Shader;
        friend class SR_GRAPH_NS::ShaderCache;

        struct SubBlock {
            uint64_t hashId;
            uint64_t size;
            uint64_t offset;
            bool hidden;
        };

    public:
        ShaderUBOBlock();
        ~ShaderUBOBlock() override;

        void Append(uint64_t hashId, uint64_t size, bool hidden);
        void Append(uint64_t hashId, uint64_t size, uint64_t alignedSize, bool hidden);

        void Init();
        void DeInit();

        void SR_FASTCALL SetField(uint64_t hashId, const void* data) noexcept;
        void SR_FASTCALL SetField(uint64_t hashId, const ShaderPropertyData& property) noexcept;

        SR_NODISCARD bool HasField(uint64_t hashId) const noexcept;

        SR_NODISCARD uint32_t GetBinding() const { return m_binding; }
        SR_NODISCARD bool Valid() const noexcept { return m_binding != SR_ID_INVALID; }

        void SetDefault(const SR_UTILS_NS::StringAtom& name, const ShaderPropertyData& value);
        void ResetDefaultValues();

    private:
        SR_NODISCARD uint64_t Align(uint64_t size) const;
        void FreeMemory(char*& pMemory);
        char* AllocMemory(uint64_t size);
        uint32_t OffsetBlock(uint32_t block);
        uint32_t TopAlign(uint32_t block);
        void BuildLookup();
        SR_NODISCARD const SubBlock* FindField(uint64_t hashId) const noexcept;

    private:
        uint32_t m_alignedBlock = 0;
        uint32_t m_align = 16;

        uint32_t m_binding = SR_ID_INVALID;

        SubBlock* m_data = nullptr;
        uint32_t m_dataCount = 0;

        /// Хеш-таблица индексов m_data с открытой адресацией, размер - степень двойки
        SR_UTILS_NS::Vector<uint32_t> m_lookup;

        uint32_t m_size = 0;
        char* m_memory = nullptr;

        bool m_initialized = false;

        struct DefaultValue {
            SR_UTILS_NS::StringAtom name;
            uint32_t size = 0;
            uint32_t offset = 0;
            ShaderPropertyData value;
        };
        SR_UTILS_NS::Vector<DefaultValue> m_defaultValues;

    };
}

#endif //SR_ENGINE_SHADERUBOBLOCK_H
