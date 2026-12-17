//
// Created by Monika on 09.04.2022.
//

#ifndef SR_ENGINE_SRSL_H
#define SR_ENGINE_SRSL_H

#include <Graphics/Pipeline/ShaderUtils.h>
#include <Graphics/Loaders/ShaderProperties.h>
#include <Graphics/Loaders/SRSLParser.h>
#include <Graphics/SRSL/ShaderType.h>

#include <Utils/Types/SortedVector.h>

namespace SR_SRSL_NS {
    struct SR_GRAPHICS_DLL_API ShaderParams : public SR_UTILS_NS::IResourceVariant {
    private:
        struct Entry {
            SR_UTILS_NS::StringAtom key;
            uint32_t position = 0;
            uint32_t size = 0;

            SR_NODISCARD bool operator<(const Entry& other) const {
                return key < other.key;
            }
            SR_NODISCARD bool operator==(const Entry& other) const {
                return key == other.key;
            }

            SR_NODISCARD SR_UTILS_NS::StringView GetValue(const SR_UTILS_NS::String& buffer) const {
                if (position + size > buffer.size() || size == 0) {
                    return {};
                }
                return SR_UTILS_NS::StringView(buffer.data() + position, size);
            }
        };
    public:
        void InitHash();

        void SetFrom(const ShaderParams& other);

        static const ShaderParams& GetDefault();

        SR_NODISCARD SR_UTILS_NS::SRHashType GetHash() const override;
        SR_NODISCARD SR_UTILS_NS::String GetHashStr() const;
        SR_NODISCARD const SR_UTILS_NS::String& GetBuffer() const { return m_buffer; }
        SR_NODISCARD bool empty() const { return m_params.empty(); }
        SR_NODISCARD const SR_UTILS_NS::SortedVector<Entry>& GetParams() const { return m_params; }
        SR_NODISCARD const SR_UTILS_NS::VertexLayoutDescriptions& GetVertexLayoutDescriptions() const { return m_vertexLayoutDescriptions; }
        SR_NODISCARD SR_UTILS_NS::VertexLayoutDescriptions& GetVertexLayoutDescriptions() { return m_vertexLayoutDescriptions; }
        void ForEach(const SR_HTYPES_NS::Function<void(SR_UTILS_NS::StringView, SR_UTILS_NS::StringView)>& callback) const;

        void Clear();

        SR_NODISCARD bool IsDefined(SR_UTILS_NS::StringView key) const;
        SR_NODISCARD SR_UTILS_NS::StringView GetParam(SR_UTILS_NS::StringView key) const;

        void SetParam(SR_UTILS_NS::StringAtom key, SR_UTILS_NS::StringView value);
        void AddDefine(SR_UTILS_NS::StringAtom define);
        void RemoveDefine(SR_UTILS_NS::StringAtom define);

        void SetVertexLayoutDescriptions(const SR_UTILS_NS::VertexLayoutDescriptionsRef& descriptions) {
            m_vertexLayoutDescriptions = descriptions.Detach();
            m_initialized = false;
        }

        SR_NODISCARD SR_UTILS_NS::String ToString() const {
            SR_UTILS_NS::String result;
            result.reserve(m_buffer.size() + m_params.size() * 16);
            for (const auto& entry : m_params) {
                result += "{}={};"_format(entry.key, entry.GetValue(m_buffer));
            }
            return result;
        }

    private:
        SR_UTILS_NS::SortedVector<Entry> m_params;
        SR_UTILS_NS::String m_buffer;

        SR_UTILS_NS::SRHashType m_hash = 0;
        bool m_initialized = false;
        SR_UTILS_NS::VertexLayoutDescriptions m_vertexLayoutDescriptions;

    };
}

#endif //SR_ENGINE_SRSL_H
