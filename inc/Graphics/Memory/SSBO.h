//
// Created by Monika on 06.07.2025.
//

#ifndef SR_ENGINE_GRAPHICS_MEMORY_SSBO_H
#define SR_ENGINE_GRAPHICS_MEMORY_SSBO_H

#include <Graphics/Memory/SSBOUsage.h>

#include <Utils/Types/RefObject.h>
#include <Utils/Types/RawPointerHolder.h>

namespace SR_GRAPH_NS {
    class RenderContext;
    class Pipeline;

    SR_ENUM_NS_STRUCT_T(SSBOFlags, uint32_t,
        None              = 0,                   /// По умолчанию, просто сырые данные, массив байт
        Counter           = 1 << 1,              /// Добавляет в начало SSBO счетчик uint32_t, который можно считывать и изменять
        Structured        = 1 << 2,              /// Говорит о том, что данные внутри SSBO структурированы, а значит надо к счетчику прибавлять 12 байт
        StructuredCounter = Counter | Structured /// Счетчик + структурированные данные
    )

    class SR_GRAPHICS_DLL_API SSBOInstance final : public SR_UTILS_NS::NonCopyable {
    public:
        using Ptr = SR_UTILS_NS::RawPointerHolder<SSBOInstance>;

    private:
        SSBOInstance();

    public:
        ~SSBOInstance() override;

    public:
        SR_NODISCARD static SSBOInstance::Ptr Create(
            uint64_t size,
            SSBOUsage usage = SSBOUsage::Auto,
            SR_UTILS_NS::StringAtom name = SR_UTILS_NS::StringAtom(),
            SSBOFlags flags = SSBOFlags::None
        );

        template<typename T> SR_NODISCARD static SSBOInstance::Ptr Create(
            uint64_t count,
            SSBOUsage usage = SSBOUsage::Auto,
            SR_UTILS_NS::StringAtom name = SR_UTILS_NS::StringAtom(),
            SSBOFlags flags = SSBOFlags::None
        ) {
            return Create(sizeof(T) * count, usage, name, flags);
        }

        void DeAllocate();

        void Resize(uint64_t size);
        void SetUsage(SSBOUsage usage);
        void SetSizeAndUsage(uint64_t size, SSBOUsage usage);
        void SetName(SR_UTILS_NS::StringAtom name);

        void Flush(uint64_t offset = SR_UINT64_MAX, uint64_t size = SR_UINT64_MAX);
        void FlushCounter();
        /// В HeadlessPipeline у буфера нет памяти: Map и MapData возвращают nullptr без ошибки
        void* Map() const;
        void* MapData() const;
        void UnMap() const;

        void UpdateSSBO(const void* pData, uint64_t size = SR_UINT64_MAX);

        void Memset(int32_t value, uint64_t offset = 0, uint64_t size = SR_UINT32_MAX);
        void ResetCounter(uint32_t value = 0);

        bool Bind(SR_UTILS_NS::StringAtom name = SR_UTILS_NS::StringAtom()) const;

        SR_NODISCARD uint64_t GetCapacity() const noexcept;
        SR_NODISCARD int32_t GetSSBO() const noexcept;
        SR_NODISCARD uint32_t GetCounter() const;
        SR_NODISCARD void* GetMappedData() const;
        SR_NODISCARD const SR_HTYPES_NS::Ref<RenderContext>& GetRenderContext() const noexcept;
        SR_NODISCARD const SR_HTYPES_NS::Ref<Pipeline>& GetPipeline() const noexcept;

    private:
        bool ReAllocate();

        SR_NODISCARD uint64_t GetCounterSize() const;
        SR_NODISCARD bool HasCounter() const;
        SR_NODISCARD bool IsStructured() const;
        SR_NODISCARD bool IsHeadless() const;

    private:
        mutable void* m_mappedData = nullptr;
        int32_t m_SSBO = SR_ID_INVALID;
        uint64_t m_size = 0;
        SR_UTILS_NS::StringAtom m_name;
        SSBOUsage m_usage = SSBOUsage::Auto;
        SSBOFlags m_flags = SSBOFlags::None;
        mutable SR_HTYPES_NS::Ref<Pipeline> m_pipeline;
        mutable SR_HTYPES_NS::Ref<RenderContext> m_renderContext;

    };
}

#endif //SR_ENGINE_GRAPHICS_MEMORY_SSBO_H
