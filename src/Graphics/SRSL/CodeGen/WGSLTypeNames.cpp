//
// Created by Monika on 12.11.2026.
//

#include <Graphics/SRSL/CodeGen/WGSLDetail.h>
#include <Graphics/SRSL/CodeGen/Common.h>

namespace SR_SRSL_NS::WGSLDetail {
    SR_UTILS_NS::StringView GenerateType(SR_UTILS_NS::StringView type) {
        SR_TRACY_ZONE;
        // ---- scalars ----
        if (type == "float")
            return "f32";
        if (type == "double")
            return "f32"; // WGSL has no f64 in shaders
        if (type == "int")
            return "i32";
        if (type == "uint")
            return "u32";
        if (type == "bool")
            return "bool";

        // ---- float vectors ----
        if (type == "vec2" || type == "vec2f")
            return "vec2<f32>";
        if (type == "vec3" || type == "vec3f")
            return "vec3<f32>";
        if (type == "vec4" || type == "vec4f")
            return "vec4<f32>";

        // ---- int vectors ----
        if (type == "ivec2")
            return "vec2<i32>";
        if (type == "ivec3")
            return "vec3<i32>";
        if (type == "ivec4")
            return "vec4<i32>";

        // ---- uint vectors ----
        if (type == "uvec2")
            return "vec2<u32>";
        if (type == "uvec3")
            return "vec3<u32>";
        if (type == "uvec4")
            return "vec4<u32>";

        // ---- bool vectors ----
        if (type == "bvec2")
            return "vec2<bool>";
        if (type == "bvec3")
            return "vec3<bool>";
        if (type == "bvec4")
            return "vec4<bool>";

        // ---- matrices (GLSL column-major → WGSL matCxR) ----
        if (type == "mat2" || type == "mat2x2")
            return "mat2x2<f32>";
        if (type == "mat3" || type == "mat3x3")
            return "mat3x3<f32>";
        if (type == "mat4" || type == "mat4x4")
            return "mat4x4<f32>";
        if (type == "mat2x3")
            return "mat2x3<f32>";
        if (type == "mat2x4")
            return "mat2x4<f32>";
        if (type == "mat3x2")
            return "mat3x2<f32>";
        if (type == "mat3x4")
            return "mat3x4<f32>";
        if (type == "mat4x2")
            return "mat4x2<f32>";
        if (type == "mat4x3")
            return "mat4x3<f32>";

        // ---- void ----
        if (type == "void")
            return "void";

        // ---- samplers — not a direct type in WGSL, but we return empty so callers skip ----
        if (type == "sampler2D")
            return {};
        if (type == "sampler2DArrayDepth")
            return {};
        if (type == "sampler3D")
            return {};
        if (type == "samplerCube")
            return {};
        if (type == "sampler2DShadow")
            return {};

        // ---- unknown / user struct → keep as-is ----
        return type;
    }

    SR_UTILS_NS::StringView VertexAttributeFormatToString(SR_UTILS_NS::VertexAttributeFormat format, uint8_t count) {
        SR_TRACY_ZONE;
        if (count == 0 || count > 4) {
            SRHalt0();
            return "unknown";
        }
        static constexpr SR_UTILS_NS::StringView types[4][4] = {{"f32", "vec2<f32>", "vec3<f32>", "vec4<f32>"},
                                                                {"i32", "vec2<i32>", "vec3<i32>", "vec4<i32>"},
                                                                {"u32", "vec2<u32>", "vec3<u32>", "vec4<u32>"},
                                                                /// форматы float16x* WebGPU подаются в шейдер как f32
                                                                {"f32", "vec2<f32>", "vec3<f32>", "vec4<f32>"}};
        return types[static_cast<uint8_t>(CodeGenDetail::GetVertexScalarKind(format))][count - 1];
    }

    bool IsWGSLReservedKeyword(SR_UTILS_NS::StringView token) {
        SR_TRACY_ZONE;
        // https://www.w3.org/TR/WGSL/#reserved-words
        static const SR_HTYPES_NS::FlatHashSet<SR_UTILS_NS::StringView> reserved = {"alias",
                                                                                    "const_assert",
                                                                                    "continuing",
                                                                                    "diagnostic",
                                                                                    "enable",
                                                                                    "fn",
                                                                                    "let",
                                                                                    "loop",
                                                                                    "override",
                                                                                    "requires",
                                                                                    "var",
                                                                                    "NULL",
                                                                                    "Self",
                                                                                    "noncoherent",
                                                                                    "target",
                                                                                    "result",
                                                                                    "output",
                                                                                    "input",
                                                                                    "type",
                                                                                    "module",
                                                                                    "abstract",
                                                                                    "active",
                                                                                    "alignas",
                                                                                    "alignof",
                                                                                    "as",
                                                                                    "asm",
                                                                                    "asm_fragment",
                                                                                    "async",
                                                                                    "attribute",
                                                                                    "auto",
                                                                                    "await",
                                                                                    "become",
                                                                                    "binding_array",
                                                                                    "cast",
                                                                                    "catch",
                                                                                    "class",
                                                                                    "co_await",
                                                                                    "co_return",
                                                                                    "co_yield",
                                                                                    "coherent",
                                                                                    "column_major",
                                                                                    "common",
                                                                                    "compile",
                                                                                    "compile_fragment",
                                                                                    "concept",
                                                                                    "const_cast",
                                                                                    "consteval",
                                                                                    "constexpr",
                                                                                    "constinit",
                                                                                    "crate",
                                                                                    "debugger",
                                                                                    "decltype",
                                                                                    "delete",
                                                                                    "demote",
                                                                                    "demote_to_helper",
                                                                                    "do",
                                                                                    "dynamic_cast",
                                                                                    "enum",
                                                                                    "explicit",
                                                                                    "export",
                                                                                    "extends",
                                                                                    "extern",
                                                                                    "external",
                                                                                    "fallthrough",
                                                                                    "filter",
                                                                                    "final",
                                                                                    "finally",
                                                                                    "friend",
                                                                                    "from",
                                                                                    "fxgroup",
                                                                                    "get",
                                                                                    "goto",
                                                                                    "groupshared",
                                                                                    "highp",
                                                                                    "impl",
                                                                                    "implements",
                                                                                    "import",
                                                                                    "inline",
                                                                                    "instanceof",
                                                                                    "interface",
                                                                                    "layout",
                                                                                    "lowp",
                                                                                    "macro",
                                                                                    "macro_rules",
                                                                                    "match",
                                                                                    "mediump",
                                                                                    "meta",
                                                                                    "mod",
                                                                                    "modf",
                                                                                    "move",
                                                                                    "mut",
                                                                                    "mutable",
                                                                                    "namespace",
                                                                                    "new",
                                                                                    "nil",
                                                                                    "noexcept",
                                                                                    "noinline",
                                                                                    "nointerpolation",
                                                                                    "noperspective",
                                                                                    "null",
                                                                                    "nullptr",
                                                                                    "of",
                                                                                    "operator",
                                                                                    "package",
                                                                                    "packoffset",
                                                                                    "partition",
                                                                                    "pass",
                                                                                    "patch",
                                                                                    "pixelfragment",
                                                                                    "precise",
                                                                                    "precision",
                                                                                    "premerge",
                                                                                    "priv",
                                                                                    "protected",
                                                                                    "pub",
                                                                                    "public",
                                                                                    "readonly",
                                                                                    "ref",
                                                                                    "regardless",
                                                                                    "register",
                                                                                    "reinterpret_cast",
                                                                                    "require",
                                                                                    "resource",
                                                                                    "restrict",
                                                                                    "self",
                                                                                    "set",
                                                                                    "shared",
                                                                                    "sizeof",
                                                                                    "smooth",
                                                                                    "snorm",
                                                                                    "static",
                                                                                    "static_assert",
                                                                                    "static_cast",
                                                                                    "std",
                                                                                    "subroutine",
                                                                                    "super",
                                                                                    "target",
                                                                                    "template",
                                                                                    "this",
                                                                                    "thread_local",
                                                                                    "throw",
                                                                                    "trait",
                                                                                    "try",
                                                                                    "typedef",
                                                                                    "typeid",
                                                                                    "typename",
                                                                                    "typeof",
                                                                                    "union",
                                                                                    "unless",
                                                                                    "unorm",
                                                                                    "unsafe",
                                                                                    "unsized",
                                                                                    "use",
                                                                                    "using",
                                                                                    "varying",
                                                                                    "virtual",
                                                                                    "volatile",
                                                                                    "wgsl",
                                                                                    "where",
                                                                                    "with",
                                                                                    "writeonly",
                                                                                    "yield"};
        return reserved.count(token) > 0;
    }

    void AppendIdentifier(SR_UTILS_NS::String& code, SR_UTILS_NS::StringView token) {
        SR_TRACY_ZONE;
        if (IsWGSLReservedKeyword(token)) {
            code += '_';
        }
        code += token;
    }

    void AppendToken(SR_UTILS_NS::String& code, SR_UTILS_NS::StringView token) {
        SR_TRACY_ZONE;
        AppendIdentifier(code, ReplaceToken(token));
    }

    SR_UTILS_NS::String SafeIdentifier(SR_UTILS_NS::StringView token) {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;
        code.reserve(token.size() + 1);
        AppendIdentifier(code, token);
        return code;
    }

    bool IsCompoundAssignment(SR_UTILS_NS::StringView token) {
        SR_TRACY_ZONE;
        return token == "+=" || token == "-=" || token == "*=" || token == "/=" || token == "%=" || token == "&=" ||
               token == "|=" || token == "^=" || token == "<<=" || token == ">>=" || token == "||=" || token == "&&=";
    }

    SR_UTILS_NS::String ToWGSLArrayType(SR_UTILS_NS::StringView baseType,
                                        const SR_UTILS_NS::Vector<uint64_t>& dims) {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;
        code.reserve(baseType.size() + dims.size() * 32);
        for (size_t i = 0; i < dims.size(); ++i) {
            code += "array<";
        }
        code += baseType;
        for (auto it = dims.rbegin(); it != dims.rend(); ++it) {
            if (*it != 0) {
                SR_UTILS_NS::FormatTo(code, ", {}", *it);
            }
            code += '>';
        }
        return code;
    }

    uint32_t SquareMatrixDimension(SR_UTILS_NS::StringView wgslType) {
        SR_TRACY_ZONE;
        if (wgslType == "mat2x2<f32>")
            return 2;
        if (wgslType == "mat3x3<f32>")
            return 3;
        if (wgslType == "mat4x4<f32>")
            return 4;
        return 0;
    }

    uint32_t MatrixColumns(SR_UTILS_NS::StringView wgslType) {
        SR_TRACY_ZONE;
        if (wgslType.size() >= 7 && wgslType.starts_with("mat") && wgslType[4] == 'x') {
            return static_cast<uint32_t>(wgslType[3] - '0');
        }
        return 0;
    }

    SR_UTILS_NS::StringView MatrixColumnType(SR_UTILS_NS::StringView wgslType) {
        SR_TRACY_ZONE;
        if (MatrixColumns(wgslType) == 0) {
            return {};
        }
        static constexpr SR_UTILS_NS::StringView columns[] = {"vec2<f32>", "vec3<f32>", "vec4<f32>"};
        return columns[wgslType[5] - '2'];
    }

    bool IsScalarType(SR_UTILS_NS::StringView wgslType) {
        SR_TRACY_ZONE;
        return wgslType == "f32" || wgslType == "i32" || wgslType == "u32";
    }

    bool NeedsFlatInterpolation(SR_UTILS_NS::StringView wgslType) {
        SR_TRACY_ZONE;
        return wgslType.find("i32") != SR_UTILS_NS::String::npos || wgslType.find("u32") != SR_UTILS_NS::String::npos ||
               wgslType.find("bool") != SR_UTILS_NS::String::npos;
    }

    char ScalarKind(SR_UTILS_NS::StringView wgslType) {
        if (wgslType == "f32" || wgslType.starts_with("vec2<f32") || wgslType.starts_with("vec3<f32") || wgslType.starts_with("vec4<f32")) {
            return 'f';
        }
        if (wgslType == "i32" || wgslType.starts_with("vec2<i32") || wgslType.starts_with("vec3<i32") || wgslType.starts_with("vec4<i32")) {
            return 'i';
        }
        if (wgslType == "u32" || wgslType.starts_with("vec2<u32") || wgslType.starts_with("vec3<u32") || wgslType.starts_with("vec4<u32")) {
            return 'u';
        }
        if (wgslType == "bool" || wgslType.starts_with("vec2<bool") || wgslType.starts_with("vec3<bool") || wgslType.starts_with("vec4<bool")) {
            return 'b';
        }
        return 0;
    }

    uint32_t VectorSize(SR_UTILS_NS::StringView wgslType) {
        if (wgslType == "f32" || wgslType == "i32" || wgslType == "u32" || wgslType == "bool") {
            return 1;
        }
        if (wgslType.size() > 4 && wgslType.starts_with("vec") && wgslType[4] == '<') {
            return static_cast<uint32_t>(wgslType[3] - '0');
        }
        return 0;
    }

    SR_UTILS_NS::StringView MakeNumericType(char scalarKind, uint32_t size) {
        static constexpr SR_UTILS_NS::StringView types[4][4] = {
            { "f32", "vec2<f32>", "vec3<f32>", "vec4<f32>" },
            { "i32", "vec2<i32>", "vec3<i32>", "vec4<i32>" },
            { "u32", "vec2<u32>", "vec3<u32>", "vec4<u32>" },
            { "bool", "vec2<bool>", "vec3<bool>", "vec4<bool>" }
        };

        if (size == 0 || size > 4) {
            return { };
        }

        switch (scalarKind) {
            case 'f':
                return types[0][size - 1];
            case 'i':
                return types[1][size - 1];
            case 'u':
                return types[2][size - 1];
            case 'b':
                return types[3][size - 1];
            default:
                return { };
        }
    }

    uint32_t SwizzleIndex(char component) {
        switch (component) {
            case 'x':
            case 'r':
            case 's':
                return 0;
            case 'y':
            case 'g':
            case 't':
                return 1;
            case 'z':
            case 'b':
            case 'p':
                return 2;
            case 'w':
            case 'a':
            case 'q':
                return 3;
            default:
                return 4;
        }
    }

    SR_UTILS_NS::SizeType FindLast(SR_UTILS_NS::StringView text, char character) {
        for (SR_UTILS_NS::SizeType i = text.size(); i > 0; --i) {
            if (text[i - 1] == character) {
                return i - 1;
            }
        }
        return SR_UTILS_NS::StringView::npos;
    }

    SR_UTILS_NS::StringView ArrayElementType(SR_UTILS_NS::StringView arrayType) {
        if (!arrayType.starts_with("array<") || arrayType.size() < 8) {
            return { };
        }

        const auto lastComma = FindLast(arrayType, ',');
        const auto lastAngle = FindLast(arrayType, '>');
        const bool hasCount = lastComma != SR_UTILS_NS::StringView::npos && arrayType.find('>', lastComma) == lastAngle;
        return arrayType.substr(6, (hasCount ? lastComma : lastAngle) - 6);
    }

    bool IsSwizzle(SR_UTILS_NS::StringView member) {
        if (member.empty() || member.size() > 4) {
            return false;
        }
        for (SR_UTILS_NS::SizeType i = 0; i < member.size(); ++i) {
            if (SwizzleIndex(member[i]) > 3) {
                return false;
            }
        }
        return true;
    }

    bool IsNumericLiteral(SR_UTILS_NS::StringView token) {
        SR_TRACY_ZONE;
        if (token.empty()) {
            return false;
        }
        return std::isdigit(static_cast<unsigned char>(token.front())) || token.front() == '.';
    }

    SR_UTILS_NS::StringView ReplaceToken(SR_UTILS_NS::StringView token) {
        SR_TRACY_ZONE;
        // Type replacements inside expressions (constructors, casts)
        if (token == "float")
            return "f32";
        if (token == "int")
            return "i32";
        if (token == "uint")
            return "u32";
        if (token == "vec2")
            return "vec2<f32>";
        if (token == "vec3")
            return "vec3<f32>";
        if (token == "vec4")
            return "vec4<f32>";
        if (token == "ivec2")
            return "vec2<i32>";
        if (token == "ivec3")
            return "vec3<i32>";
        if (token == "ivec4")
            return "vec4<i32>";
        if (token == "uvec2")
            return "vec2<u32>";
        if (token == "uvec3")
            return "vec3<u32>";
        if (token == "uvec4")
            return "vec4<u32>";
        if (token == "bvec2")
            return "vec2<bool>";
        if (token == "bvec3")
            return "vec3<bool>";
        if (token == "bvec4")
            return "vec4<bool>";
        if (token == "mat2")
            return "mat2x2<f32>";
        if (token == "mat3")
            return "mat3x3<f32>";
        if (token == "mat4")
            return "mat4x4<f32>";

        // Builtin functions that differ
        if (token == "mix")
            return "mix";
        if (token == "fract")
            return "fract";
        if (token == "dFdx")
            return "dpdx";
        if (token == "dFdy")
            return "dpdy";
        if (token == "inversesqrt")
            return "inverseSqrt";
        if (token == "fma")
            return "fma";
        if (token == "mod")
            return ""; // handled in GenerateExpression as %
        if (token == "atan")
            return "atan2";
        if (token == "bitCount")
            return "countOneBits";
        if (token == "findMSB")
            return "firstLeadingBit";
        if (token == "findLSB")
            return "firstTrailingBit";
        if (token == "bitfieldExtract")
            return "extractBits";
        if (token == "bitfieldReverse")
            return "reverseBits";
        // texture/textureSample/textureLod are handled specially in GenerateExpression
        // to inject the sampler argument — these mappings are kept as fallback identifiers.
        if (token == "texture")
            return "textureSample";
        if (token == "textureLod")
            return "textureSampleLevel";

        // GLSL textureSize → WGSL textureDimensions
        if (token == "textureSize")
            return "textureDimensions";

        // GLSL barrier → WGSL workgroupBarrier
        if (token == "barrier")
            return "workgroupBarrier";

        // GLSL builtins → модульные private-переменные, которые заполняет точка входа
        if (token == "gl_Position")
            return "OUT_POSITION";
        if (token == "gl_FragCoord")
            return "FRAG_COORD";
        if (token == "gl_FragDepth")
            return "FRAG_DEPTH";
        if (token == "gl_PointSize")
            return "_sr_point_size";
        if (token == "gl_VertexIndex")
            return "VERTEX_INDEX";
        if (token == "gl_InstanceIndex")
            return "INSTANCE_INDEX";
        if (token == "gl_GlobalInvocationID")
            return "GLOBAL_INVOCATION_ID";
        if (token == "gl_LocalInvocationID")
            return "LOCAL_INVOCATION_ID";
        if (token == "gl_WorkGroupID")
            return "WORK_GROUP_ID";
        if (token == "gl_NumWorkGroups")
            return "NUM_WORK_GROUPS";
        if (token == "gl_LocalInvocationIndex")
            return "LOCAL_INVOCATION_INDEX";

        return token;
    }
} // namespace SR_SRSL_NS::WGSLDetail
