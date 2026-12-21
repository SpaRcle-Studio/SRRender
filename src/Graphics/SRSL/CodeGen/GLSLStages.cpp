//
// Created by Monika on 12.11.2026.
//

#include <Graphics/SRSL/CodeGen/GLSLGenerator.h>
#include <Graphics/SRSL/Shader.h>
#include <Graphics/SRSL/ShaderVariables.h>
#include <Enum/VertexAttribute.hpp>
#include <Enum/VertexAttributeFormat.hpp>

namespace SR_SRSL_NS {
    SR_UTILS_NS::StringView ToGLSLType(SR_UTILS_NS::VertexAttributeFormat format, uint8_t count) {
        SR_TRACY_ZONE;
        if (count == 0 || count > 4) { SRHalt0(); return "unknown"; }
        static constexpr SR_UTILS_NS::StringView types[4][4] = {
            { "float", "vec2", "vec3", "vec4" },
            { "int", "ivec2", "ivec3", "ivec4" },
            { "uint", "uvec2", "uvec3", "uvec4" },
            { "float", "vec2", "vec3", "vec4" }
        };
        return types[static_cast<uint8_t>(CodeGenDetail::GetVertexScalarKind(format))][count - 1];
    }

    SR_UTILS_NS::String GLSLGenerator::GenerateStage(ShaderStage stage, const SR_UTILS_NS::String& globalsCode) {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;
        code.reserve(4096);

        code += "/// [WARNING: THIS FILE WAS CREATED BY SRSL CODE GENERATION]\n\n";
        CodeGenDetail::Append(code, "/// Shader stage: ", SR_UTILS_NS::EnumReflector::ToStringAtom(stage), "\n");
        CodeGenDetail::Append(code, "/// Shader type: ", SR_UTILS_NS::EnumReflector::ToStringAtom(m_shader->GetType()), "\n");
        code += "/// Shader macros:\n";
        m_shader->GetMacros().ForEach([&](auto&& key, auto&& value) {
            SR_UTILS_NS::FormatTo(code, "///\t\t{} = {}\n", key, value);
        });
        code += "\n";

        CodeGenDetail::Append(code, "#version ", GetVersion(stage), "\n\n");

        if (m_shader->IsGLayerUsed()) {
            code += "#extension GL_ARB_shader_viewport_layer_array : enable\n\n";
            code += "#extension GL_NV_viewport_array2 : enable\n\n";
        }

        if (auto&& vertexLocations = GenerateInputLocations(stage); !vertexLocations.empty()) {
            CodeGenDetail::Append(code, vertexLocations, "\n");
        }

        if (auto&& vertexLocations = GenerateOutputLocations(stage); !vertexLocations.empty()) {
            CodeGenDetail::Append(code, vertexLocations, "\n");
        }

        if (auto&& constantsCode = GenerateConstants(stage); !constantsCode.empty()) {
            CodeGenDetail::Append(code, constantsCode, "\n");
        }

        auto&& entryPoint = SR_SRSL_ENTRY_POINTS.at(stage);
        if (auto&& pFunctionCallStack = m_shader->GetUseStack()->FindFunction(entryPoint)) {
            for (auto&& pUnit : m_shader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
                if (auto&& pStructure = dynamic_cast<const SRSLStructureStatement*>(pUnit)) {
                    if (!pFunctionCallStack->IsStructUsed(pStructure->pName->token)) {
                        continue;
                    }

                    SR_UTILS_NS::String structureCode = GenerateStructure(pStructure, 0);
                    if (structureCode.empty()) {
                        continue;
                    }

                    CodeGenDetail::Append(code, structureCode, "\n\n");
                }
            }

            for (auto&& [name, pVariable] : m_shader->GetSharedWorkgroup()) {
                if (stage != ShaderStage::Compute || !pFunctionCallStack->IsVariableUsed(name)) {
                    continue;
                }

                auto&& type = GenerateVariable(pVariable, 0);
                SR_UTILS_NS::FormatTo(code, "shared {};\n", type);
            }
        }

        if (auto&& uniformsCode = GenerateUniforms(stage); !uniformsCode.empty()) {
            CodeGenDetail::Append(code, uniformsCode, "\n");
        }

        if (auto&& mutableGlobalsCode = GenerateMutableGlobals(stage); !mutableGlobalsCode.empty()) {
            CodeGenDetail::Append(code, mutableGlobalsCode, "\n");
        }

        code += globalsCode;

        if (auto&& prototypesCode = GeneratePrototypes(stage); !prototypesCode.empty()) {
            CodeGenDetail::Append(code, prototypesCode, "\n");
        }

        if (auto&& pFunctionCallStack = m_shader->GetUseStack()->FindFunction(entryPoint)) {
            for (auto&& pUnit : m_shader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
                if (auto&& pFunction = dynamic_cast<const SRSLFunction*>(pUnit)) {
                    if (IsShaderEntryPoint(pFunction->GetName()) || !pFunctionCallStack->IsFunctionUsed(pFunction->pName->token)) {
                        continue;
                    }

                    AppendFunction(code, pFunction, 0);
                    code += "\n\n";
                }
            }
        }

        return code;
    }

    SR_UTILS_NS::String GLSLGenerator::GenerateVertexStage() {
        SR_TRACY_ZONE;
        auto&& entryPoint = SR_SRSL_ENTRY_POINTS.at(ShaderStage::Vertex);
        auto&& pStageFunction = m_shader->GetAnalyzedTree()->pLexicalTree->FindFunction(entryPoint);
        auto&& pUseStackFunction = m_shader->GetUseStack()->FindFunction(entryPoint);
        if (!pStageFunction || !pUseStackFunction) {
            return { };
        }

        const bool isOutPositionUsed = pUseStackFunction->IsVariableUsed("OUT_POSITION");
        const bool isVertexIndexUsed = m_shader->GetUseStack()->IsVariableUsedInEntryPoints("VERTEX_INDEX");

        SR_UTILS_NS::String globalsCode;

        /// Основной проход сравнивает глубину с предварительным на равенство: позиция обязана совпасть бит в бит
        if (m_shader->GetCreateInfo().depthPrepass) {
            globalsCode += "invariant gl_Position;\n\n";
        }

        if (isOutPositionUsed) {
            globalsCode += "vec4 OUT_POSITION;\n\n";
        }

        SR_UTILS_NS::String code = GenerateStage(ShaderStage::Vertex, globalsCode);

        SR_UTILS_NS::String preCode;

        auto&& vertexLayoutDescriptions = m_shader->GetCreateInfo().vertexLayoutDescriptions;

        vertexLayoutDescriptions.ForEachAttribute([&](const SR_UTILS_NS::VertexAttributeDescription& vertexLayoutDescription, uint32_t) {
            SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(vertexLayoutDescription.attribute);
            if (IsSharedName(attributeName)) {
                return;
            }
            SR_UTILS_NS::FormatTo(preCode, "{}{} = {}_INPUT;\n", GenerateTab(1).c_str(), attributeName, attributeName);
        });

        const auto varyings = CollectVaryings();

        CodeGenDetail::ForEachVertexAttribute([&](SR_UTILS_NS::VertexAttribute attribute) {
            if (vertexLayoutDescriptions.Find(attribute)) {
                return;
            }

            const SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(attribute);
            if (IsSharedName(attributeName)) {
                return;
            }

            if (!pUseStackFunction->IsVariableUsed(attributeName) && !IsVaryingName(varyings, attributeName)) {
                return;
            }

            const auto type = GetFallbackAttributeType(attribute);
            SR_UTILS_NS::FormatTo(preCode, "{}{} = {}(0);\n", GenerateTab(1).c_str(), attributeName, type);
        });

        if (isVertexIndexUsed) {
            CodeGenDetail::Append(preCode, GenerateTab(1), "VERTEX_INDEX = gl_VertexIndex;\n");
        }

        preCode += GenerateMutableGlobalsInit(ShaderStage::Vertex);

        SR_UTILS_NS::String postCode;

        if (isOutPositionUsed) {
            CodeGenDetail::Append(postCode, GenerateTab(1), "gl_Position = OUT_POSITION;\n");
        }
        else if (vertexLayoutDescriptions.Find(SR_UTILS_NS::VertexAttribute::Position)) {
            CodeGenDetail::Append(postCode, GenerateTab(1), "gl_Position = vec4(VERTEX, 1.0);\n");
        }

        m_pEntryPostCode = &postCode;
        AppendFunction(code, pStageFunction, 0, preCode, postCode);
        m_pEntryPostCode = nullptr;

        return code;
    }

    SR_UTILS_NS::String GLSLGenerator::GenerateFragmentStage() {
        SR_TRACY_ZONE;
        auto&& entryPoint = SR_SRSL_ENTRY_POINTS.at(ShaderStage::Fragment);
        auto&& pStageFunction = m_shader->GetAnalyzedTree()->pLexicalTree->FindFunction(entryPoint);
        auto&& pUseStackFunction = m_shader->GetUseStack()->FindFunction(entryPoint);
        if (!pStageFunction || !pUseStackFunction) {
            return { };
        }

        const bool isColorPassDefined = m_shader->IsMacroDefined(SHADER_MACRO_SR_DEFINE_COLOR_PASS);
        const bool isDepthOnlyPass = m_shader->IsMacroDefined(SHADER_MACRO_SR_DEFINE_CASCADED_SHADOW_MAP_PASS)
            || m_shader->IsMacroDefined(SHADER_MACRO_SR_DEFINE_DEPTH_PREPASS);
        const bool isColorUsed = isColorPassDefined || pUseStackFunction->IsVariableUsed("COLOR");
        const bool isFragCoordUsed = pUseStackFunction->IsVariableUsed("FRAG_COORD");

        SR_UTILS_NS::String globalsCode;

        if (isColorUsed) {
            globalsCode += "vec4 COLOR;\n\n";
        }

        if (isFragCoordUsed) {
            globalsCode += "vec4 FRAG_COORD;\n\n";
        }

        uint64_t outLocation = 0;
        bool hasOutLayers = false;
        SR_UTILS_NS::Vector<SR_UTILS_NS::StringView> zeroLayers;
        for (auto&& layer : SR_SRSL_DEFAULT_OUT_LAYERS) {
            const bool isNeedMain = layer == SR_SRSL_MAIN_OUT_LAYER && isColorUsed;
            if (isNeedMain || pUseStackFunction->IsVariableUsed(layer)) {
                if (m_shader->IsMacroDefined(SR_SRSL_DEFAULT_OUT_LAYERS_USE_MACRO[outLocation])) {
                    SR_UTILS_NS::FormatTo(globalsCode, "layout (location = {}) out vec4 {};\n", outLocation, layer);
                }
                else {
                    SR_UTILS_NS::FormatTo(globalsCode, "vec4 {}; /// emulate location {}\n", layer, outLocation);
                }
                hasOutLayers = true;
            }
            /// Невыведенное вложение в Vulkan получает неопределённое значение; ноль, как нулевой FragmentOutput в WGSL
            else if (!isDepthOnlyPass && m_shader->IsMacroDefined(SR_SRSL_DEFAULT_OUT_LAYERS_USE_MACRO[outLocation])) {
                SR_UTILS_NS::FormatTo(globalsCode, "layout (location = {}) out vec4 {};\n", outLocation, layer);
                zeroLayers.emplace_back(layer);
                hasOutLayers = true;
            }
            ++outLocation;
        }

        if (hasOutLayers) {
            globalsCode += "\n";
        }

        SR_UTILS_NS::String code = GenerateStage(ShaderStage::Fragment, globalsCode);

        SR_UTILS_NS::String preCode;

        if (isFragCoordUsed) {
            CodeGenDetail::Append(preCode, GenerateTab(1), "FRAG_COORD = gl_FragCoord;\n\n");
        }

        preCode += GenerateMutableGlobalsInit(ShaderStage::Fragment);

        for (auto&& layer : zeroLayers) {
            SR_UTILS_NS::FormatTo(preCode, "{}{} = vec4(0.0);\n", GenerateTab(1), layer);
        }

        SR_UTILS_NS::String postCode;

        if (isColorUsed) {
            SR_UTILS_NS::FormatTo(postCode, "{}{} = COLOR;\n", GenerateTab(1), SR_SRSL_MAIN_OUT_LAYER);
        }

        /// color buffer pass code
        if (isColorPassDefined) {
            const bool discardExists = m_shader->GetAnalyzedTree()->pLexicalTree->FindFunction("fragment_color_buffer_discard") != nullptr;
            if (discardExists) {
                CodeGenDetail::Append(postCode, GenerateTab(1), "fragment_color_buffer_discard();\n");
            }
            preCode += GenerateTab(1);
            SR_UTILS_NS::FormatTo(preCode, "COLOR = vec4({}, 1.0);\n", SHADER_PC_COLOR_BUFFER_VALUE);
        }
        else if (isDepthOnlyPass) {
            const bool discardExists = m_shader->GetAnalyzedTree()->pLexicalTree->FindFunction("fragment_depth_buffer_discard") != nullptr;
            if (discardExists) {
                CodeGenDetail::Append(postCode, GenerateTab(1), "fragment_depth_buffer_discard();\n");
            }
        }

        m_pEntryPostCode = &postCode;
        AppendFunction(code, pStageFunction, 0, preCode, postCode);
        m_pEntryPostCode = nullptr;

        return code;
    }

    SR_UTILS_NS::String GLSLGenerator::GenerateComputeStage() {
        SR_TRACY_ZONE;
        auto&& entryPoint = SR_SRSL_ENTRY_POINTS.at(ShaderStage::Compute);
        auto&& pStageFunction = m_shader->GetAnalyzedTree()->pLexicalTree->FindFunction(entryPoint);
        auto&& pUseStackFunction = m_shader->GetUseStack()->FindFunction(entryPoint);
        if (!pStageFunction || !pUseStackFunction) {
            return { };
        }

        struct ComputeBuiltIn {
            SR_UTILS_NS::StringView name;
            SR_UTILS_NS::StringView type;
            SR_UTILS_NS::StringView source;
        };

        static constexpr ComputeBuiltIn builtIns[] = {
            { "GLOBAL_INVOCATION_ID", "uvec3", "gl_GlobalInvocationID" },
            { "WORK_GROUP_ID", "uvec3", "gl_WorkGroupID" },
            { "NUM_WORK_GROUPS", "uvec3", "gl_NumWorkGroups" },
            { "LOCAL_INVOCATION_ID", "uvec3", "gl_LocalInvocationID" },
            { "LOCAL_INVOCATION_INDEX", "uint", "gl_LocalInvocationIndex" },
        };

        SR_UTILS_NS::String globalsCode;
        SR_UTILS_NS::String preCode;

        for (auto&& builtIn : builtIns) {
            if (!pUseStackFunction->IsVariableUsed(builtIn.name)) {
                continue;
            }

            SR_UTILS_NS::FormatTo(globalsCode, "{} {};\n", builtIn.type, builtIn.name);
            SR_UTILS_NS::FormatTo(preCode, "{}{} = {};\n", GenerateTab(1).c_str(), builtIn.name, builtIn.source);
        }

        if (!globalsCode.empty()) {
            globalsCode += "\n";
        }

        preCode += GenerateMutableGlobalsInit(ShaderStage::Compute);

        auto&& code = GenerateStage(ShaderStage::Compute, globalsCode);
        AppendFunction(code, pStageFunction, 0, preCode, SR_UTILS_NS::String());

        return code;
    }

    SR_UTILS_NS::StringView GLSLGenerator::GetVersion(ShaderStage stage) const {
        SR_TRACY_ZONE;
        return "450";
    }

    uint32_t GLSLGenerator::GetLocationMultiplier(const SR_UTILS_NS::StringView& type) const {
        SR_TRACY_ZONE;
        if (type == "mat4") {
            return 4;
        }
        else if (type == "mat3") {
            return 3;
        }
        else if (type == "mat2") {
            return 2;
        }
        return 1;
    }

    bool GLSLGenerator::IsSharedName(SR_UTILS_NS::StringView name) const {
        for (auto&& [sharedName, pVariable] : m_shader->GetShared()) {
            if (sharedName == name) {
                return true;
            }
        }
        return false;
    }

    bool GLSLGenerator::IsVaryingName(const SR_UTILS_NS::Vector<Varying>& varyings, SR_UTILS_NS::StringView name) const {
        for (auto&& varying : varyings) {
            if (varying.name == name) {
                return true;
            }
        }
        return false;
    }

    SR_UTILS_NS::String GLSLGenerator::GetFallbackAttributeType(SR_UTILS_NS::VertexAttribute attribute) const {
        SR_UTILS_NS::VertexAttributeFormat format;
        uint8_t count = 0;
        CodeGenDetail::GetDefaultVertexAttributeFormat(attribute, m_shader->GetType(), format, count);
        return SR_UTILS_NS::String(ToGLSLType(format, count));
    }

    SR_UTILS_NS::Vector<GLSLGenerator::Varying> GLSLGenerator::CollectVaryings() const {
        SR_UTILS_NS::Vector<Varying> varyings;

        auto&& pUseStack = m_shader->GetUseStack();
        if (!pUseStack->FindFunction(SR_SRSL_ENTRY_POINTS.at(ShaderStage::Fragment))) {
            return varyings;
        }

        auto&& isUsedInFragment = [&](SR_UTILS_NS::StringView name) {
            return pUseStack->IsVariableUsedInEntryPoint(ShaderStage::Fragment, name);
        };

        const SR_UTILS_NS::VertexLayoutDescriptions& descriptions = m_shader->GetCreateInfo().vertexLayoutDescriptions;

        descriptions.ForEachAttribute([&](const SR_UTILS_NS::VertexAttributeDescription& vertexAttribute, uint32_t) {
            const SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(vertexAttribute.attribute);
            if (IsSharedName(attributeName) || !isUsedInFragment(attributeName)) {
                return;
            }

            const SR_UTILS_NS::String type(ToGLSLType(vertexAttribute.format, vertexAttribute.count));
            varyings.emplace_back(Varying { attributeName, type, IsFlatType(type) });
        });

        CodeGenDetail::ForEachVertexAttribute([&](SR_UTILS_NS::VertexAttribute attribute) {
            const SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(attribute);
            if (descriptions.Find(attribute) || IsSharedName(attributeName) || !isUsedInFragment(attributeName)) {
                return;
            }

            const SR_UTILS_NS::String type = GetFallbackAttributeType(attribute);
            varyings.emplace_back(Varying { attributeName, type, IsFlatType(type) });
        });

        for (auto&& [name, pVariable] : m_shader->GetShared()) {
            if (!isUsedInFragment(name)) {
                continue;
            }

            const SR_UTILS_NS::String type(ReplaceToken(SRSLTypeInfo::Instance().GetTypeName(pVariable->pType), true));
            varyings.emplace_back(Varying { name, type, IsFlatType(type) });
        }

        if (isUsedInFragment("VERTEX_INDEX")) {
            varyings.emplace_back(Varying { "VERTEX_INDEX", "int", true });
        }

        return varyings;
    }

    SR_UTILS_NS::String GLSLGenerator::GenerateInputLocations(ShaderStage stage) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        uint32_t location = 0;

        if (stage == ShaderStage::Vertex) {
            const SR_UTILS_NS::VertexLayoutDescriptions& descriptions = m_shader->GetCreateInfo().vertexLayoutDescriptions;

            descriptions.ForEachAttribute([&](const SR_UTILS_NS::VertexAttributeDescription& vertexAttribute, uint32_t) {
                SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(vertexAttribute.attribute);
                SR_UTILS_NS::StringView attributeType = ToGLSLType(vertexAttribute.format, vertexAttribute.count);
                SR_UTILS_NS::FormatTo(code, "layout (location = {}) in {} {}_INPUT;\n", location, attributeType, attributeName);
                location += GetLocationMultiplier(attributeType);
            });
        }
        else if (stage == ShaderStage::Fragment) {
            for (auto&& varying : CollectVaryings()) {
                SR_UTILS_NS::FormatTo(code, "layout (location = {}) {}in {} {};\n", location, varying.isFlat ? "flat " : "", varying.type, varying.name);
                location += GetLocationMultiplier(varying.type);
            }
        }
        else if (stage == ShaderStage::Compute) {
            auto&& pComputeFunction = m_shader->GetAnalyzedTree()->pLexicalTree->FindFunction("compute");
            if (pComputeFunction) {
                auto&& threadsDecorator = pComputeFunction->pDecorators ? pComputeFunction->pDecorators->Find("THREADS") : nullptr;
                if (threadsDecorator && threadsDecorator->args.size() == 3) {
                    SR_UTILS_NS::FormatTo(code, "layout (local_size_x = {}, local_size_y = {}, local_size_z = {}) in;\n",
                        threadsDecorator->args[0]->token,
                        threadsDecorator->args[1]->token,
                        threadsDecorator->args[2]->token
                    );
                }
                else {
                    SR_ERROR("GLSLGenerator::GenerateInputLocations() : invalid threads decorator for compute function!"
                        "\n\tShader: {}", m_shader->GetPath()
                    );
                }
            }
        }

        return code;
    }

    SR_UTILS_NS::String GLSLGenerator::GenerateOutputLocations(ShaderStage stage) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        if (stage != ShaderStage::Vertex) {
            return code;
        }

        auto&& pFunction = m_shader->GetUseStack()->FindFunction(SR_SRSL_ENTRY_POINTS.at(stage));
        const auto varyings = CollectVaryings();

        uint32_t location = 0;
        for (auto&& varying : varyings) {
            SR_UTILS_NS::FormatTo(code, "layout (location = {}) {}out {} {};\n", location, varying.isFlat ? "flat " : "", varying.type, varying.name);
            location += GetLocationMultiplier(varying.type);
        }

        const SR_UTILS_NS::VertexLayoutDescriptions& descriptions = m_shader->GetCreateInfo().vertexLayoutDescriptions;

        descriptions.ForEachAttribute([&](const SR_UTILS_NS::VertexAttributeDescription& vertexAttribute, uint32_t) {
            const SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(vertexAttribute.attribute);
            if (IsSharedName(attributeName) || IsVaryingName(varyings, attributeName)) {
                return;
            }
            SR_UTILS_NS::FormatTo(code, "{} {};\n", ToGLSLType(vertexAttribute.format, vertexAttribute.count), attributeName);
        });

        CodeGenDetail::ForEachVertexAttribute([&](SR_UTILS_NS::VertexAttribute attribute) {
            const SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(attribute);
            if (descriptions.Find(attribute) || IsSharedName(attributeName) || IsVaryingName(varyings, attributeName)) {
                return;
            }

            if (!pFunction || !pFunction->IsVariableUsed(attributeName)) {
                return;
            }

            SR_UTILS_NS::FormatTo(code, "{} {};\n", GetFallbackAttributeType(attribute), attributeName);
        });

        for (auto&& [name, pVariable] : m_shader->GetShared()) {
            if (IsVaryingName(varyings, name) || !pFunction || !pFunction->IsVariableUsed(name)) {
                continue;
            }

            SR_UTILS_NS::FormatTo(code, "{} {};\n", ReplaceToken(SRSLTypeInfo::Instance().GetTypeName(pVariable->pType), true), name);
        }

        if (!IsVaryingName(varyings, "VERTEX_INDEX") && m_shader->GetUseStack()->IsVariableUsedInEntryPoints("VERTEX_INDEX")) {
            code += "int VERTEX_INDEX;\n";
        }

        return code;
    }

    SR_UTILS_NS::String GLSLGenerator::GenerateConstants(ShaderStage stage) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        auto&& pFunction = m_shader->GetUseStack()->FindFunction(SR_SRSL_ENTRY_POINTS.at(stage));
        if (!pFunction) {
            return code;
        }

        SR_UTILS_NS::Vector<const SRSLVariable*> constants;
        for (auto&& pUnit : m_shader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
            auto&& pVariable = dynamic_cast<const SRSLVariable*>(pUnit);
            if (pVariable && pVariable->pDecorators && pVariable->pDecorators->Find("const") && !pVariable->pDecorators->Find("uniform")) {
                constants.emplace_back(pVariable);
            }
        }

        SR_UTILS_NS::Vector<bool> isUsed;
        isUsed.reserve(constants.size());
        for (auto&& pConstant : constants) {
            isUsed.emplace_back(pFunction->IsVariableUsed(pConstant->pName->GetAsName()));
        }

        /// константа может использоваться только в инициализаторе другой используемой константы
        bool isChanged = true;
        while (isChanged) {
            isChanged = false;
            for (SR_UTILS_NS::SizeType i = 0; i < constants.size(); ++i) {
                if (!isUsed[i] || !constants[i]->pExpr) {
                    continue;
                }

                for (SR_UTILS_NS::SizeType j = 0; j < constants.size(); ++j) {
                    if (!isUsed[j] && CodeGenDetail::IsIdentifierUsed(constants[i]->pExpr, constants[j]->pName->GetAsName())) {
                        isUsed[j] = true;
                        isChanged = true;
                    }
                }
            }
        }

        for (SR_UTILS_NS::SizeType i = 0; i < constants.size(); ++i) {
            if (!isUsed[i]) {
                continue;
            }

            CodeGenDetail::Append(code, "const ", GenerateVariable(constants[i], 0), ";\n\n");
        }

        return code;
    }

    bool GLSLGenerator::IsMutableGlobal(const SRSLVariable* pVariable) {
        if (!pVariable || pVariable->pDecorators || !pVariable->pType || !pVariable->pName) {
            return false;
        }
        return !IsShaderSetting(pVariable->pType->token);
    }

    SR_UTILS_NS::String GLSLGenerator::GenerateMutableGlobals(ShaderStage stage) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        auto&& pFunction = m_shader->GetUseStack()->FindFunction(SR_SRSL_ENTRY_POINTS.at(stage));
        if (!pFunction) {
            return code;
        }

        for (auto&& pUnit : m_shader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
            auto&& pVariable = dynamic_cast<const SRSLVariable*>(pUnit);
            if (!IsMutableGlobal(pVariable) || !pFunction->IsVariableUsed(pVariable->pName->GetAsName())) {
                continue;
            }

            AppendType(code, pVariable->pType, 0);
            code += " ";
            AppendName(code, pVariable->pName, 0);
            code += ";\n";
        }

        return code;
    }

    SR_UTILS_NS::String GLSLGenerator::GenerateMutableGlobalsInit(ShaderStage stage) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        auto&& pFunction = m_shader->GetUseStack()->FindFunction(SR_SRSL_ENTRY_POINTS.at(stage));
        if (!pFunction) {
            return code;
        }

        /// GLSL не допускает неконстантных инициализаторов у глобальных переменных
        for (auto&& pUnit : m_shader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
            auto&& pVariable = dynamic_cast<const SRSLVariable*>(pUnit);
            if (!IsMutableGlobal(pVariable) || !pVariable->pExpr || !pFunction->IsVariableUsed(pVariable->pName->GetAsName())) {
                continue;
            }

            code += GenerateTab(1);
            AppendName(code, pVariable->pName, 0);
            code += " = ";
            AppendExpression(code, pVariable->pExpr);
            code += ";\n";
        }

        return code;
    }

    SR_UTILS_NS::String GLSLGenerator::GeneratePrototypes(ShaderStage stage) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        auto&& pFunctionCallStack = m_shader->GetUseStack()->FindFunction(SR_SRSL_ENTRY_POINTS.at(stage));
        if (!pFunctionCallStack) {
            return code;
        }

        for (auto&& pUnit : m_shader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
            auto&& pFunction = dynamic_cast<const SRSLFunction*>(pUnit);
            if (!pFunction || IsShaderEntryPoint(pFunction->GetName()) || !pFunctionCallStack->IsFunctionUsed(pFunction->pName->token)) {
                continue;
            }

            AppendType(code, pFunction->pType, 0);
            code += " ";
            AppendName(code, pFunction->pName, 0);
            code += "(";

            for (uint32_t i = 0; i < pFunction->args.size(); ++i) {
                AppendVariable(code, pFunction->args[i], 0);
                if (i + 1 < pFunction->args.size()) {
                    code += ", ";
                }
            }

            code += ");\n";
        }

        return code;
    }

    bool GLSLGenerator::IsFlatType(const SR_UTILS_NS::StringView type) const {
        SR_TRACY_ZONE;
        return type == "int" || type == "uint" || type == "bool"
            || type == "ivec2" || type == "ivec3" || type == "ivec4"
            || type == "uvec2" || type == "uvec3" || type == "uvec4"
            || type == "bvec2" || type == "bvec3" || type == "bvec4";
    }
}
