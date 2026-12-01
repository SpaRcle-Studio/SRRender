//
// Created by Monika on 01.12.2026.
//

#include <Graphics/Render/ShaderGlobals.h>
#include <Graphics/Types/Shader.h>

#include <Utils/Types/LockGuard.h>

#include <Codegen/ShaderGlobals.generated.hpp>

namespace SR_GRAPH_NS {
    /// Скрипты получают Instance() только у синглтонов, созданных до регистрации биндингов
    SR_MAYBE_UNUSED auto&& shaderGlobalsInstance = ShaderGlobals::Instance();

    void ShaderGlobals::SetFloat(const SR_UTILS_NS::String& name, float_t value) {
        SR_LOCK_GUARD;
        GetOrAdd(name).data[0] = SR_MATH_NS::FVector4(value, 0.f, 0.f, 0.f);
    }

    void ShaderGlobals::SetVector(const SR_UTILS_NS::String& name, float_t x, float_t y, float_t z, float_t w) {
        SR_LOCK_GUARD;
        GetOrAdd(name).data[0] = SR_MATH_NS::FVector4(x, y, z, w);
    }

    void ShaderGlobals::SetArrayElement(const SR_UTILS_NS::String& name, uint32_t index, float_t x, float_t y, float_t z, float_t w) {
        if (index >= ARRAY_CAPACITY) {
            SR_ERROR("ShaderGlobals::SetArrayElement() : index {} of \"{}\" is out of range, capacity is {}", index, name, ARRAY_CAPACITY);
            return;
        }

        SR_LOCK_GUARD;
        GetOrAdd(name).data[index] = SR_MATH_NS::FVector4(x, y, z, w);
    }

    void ShaderGlobals::Remove(const SR_UTILS_NS::String& name) {
        const uint64_t hashId = SR_UTILS_NS::StringAtom(name);

        SR_LOCK_GUARD;

        for (auto it = m_values.begin(); it != m_values.end(); ++it) {
            if (it->hashId == hashId) {
                m_values.erase(it);
                return;
            }
        }
    }

    void ShaderGlobals::Clear() {
        SR_LOCK_GUARD;
        m_values.clear();
    }

    void ShaderGlobals::UseUniforms(SR_GTYPES_NS::Shader& shader) const {
        SR_LOCK_GUARD;

        for (auto&& value : m_values) {
            shader.SetValue<false>(value.hashId, value.data.data());
        }
    }

    ShaderGlobalValue& ShaderGlobals::GetOrAdd(const SR_UTILS_NS::String& name) {
        const uint64_t hashId = SR_UTILS_NS::StringAtom(name);

        for (auto&& value : m_values) {
            if (value.hashId == hashId) {
                return value;
            }
        }

        auto&& value = m_values.emplace_back();
        value.hashId = hashId;
        value.data.resize(ARRAY_CAPACITY, SR_MATH_NS::FVector4(0.f, 0.f, 0.f, 0.f));
        return value;
    }
}
