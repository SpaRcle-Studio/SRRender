//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_SHADER_GLOBALS_H
#define SR_ENGINE_GRAPHICS_SHADER_GLOBALS_H

#include <Graphics/stdInclude.h>

#include <Utils/TypeTraits/SRClass.h>
#include <Utils/Common/Singleton.h>
#include <Utils/Math/Vector4.h>

namespace SR_GTYPES_NS {
    class Shader;
}

namespace SR_GRAPH_NS {
    struct ShaderGlobalValue {
        uint64_t hashId = 0;
        /// Скаляр и вектор - в первом элементе
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> data;
    };

    /// Значения общего блока шейдеров, которые задаёт игра. Шейдер объявляет поле с тем же именем:
    /// [[uniform(SHARED)]] float name; vec4 name; или vec4[N] name; при N не больше ARRAY_CAPACITY.
    /// Значения получают шейдеры мешей, неба и пост-эффектов каждый кадр; шейдер без такого поля их не видит.
    /// @noCopyable @noMovable
    class SR_GRAPHICS_DLL_API ShaderGlobals : public SR_UTILS_NS::Singleton<ShaderGlobals>, public SR_UTILS_NS::SRClass {
        SR_REGISTER_SINGLETON(ShaderGlobals)
        SR_CLASS()
    public:
        /// Значение копируется в шейдер по размеру поля шейдера, а не по заданному типу: любое значение хранится
        /// массивом этой длины, чтобы поле другого типа или большего размера не читало за пределами
        static constexpr uint32_t ARRAY_CAPACITY = 64;

    public:
        /// @method
        void SetFloat(const SR_UTILS_NS::String& name, float_t value);
        /// @method
        void SetVector(const SR_UTILS_NS::String& name, float_t x, float_t y, float_t z, float_t w);
        /// Незаданные элементы массива - нули
        /// @method
        void SetArrayElement(const SR_UTILS_NS::String& name, uint32_t index, float_t x, float_t y, float_t z, float_t w);
        /// @method
        void Remove(const SR_UTILS_NS::String& name);
        /// @method
        void Clear();

        void UseUniforms(SR_GTYPES_NS::Shader& shader) const;

    private:
        ShaderGlobalValue& GetOrAdd(const SR_UTILS_NS::String& name);

    private:
        SR_UTILS_NS::Vector<ShaderGlobalValue> m_values;

    };
}

#endif //SR_ENGINE_GRAPHICS_SHADER_GLOBALS_H
