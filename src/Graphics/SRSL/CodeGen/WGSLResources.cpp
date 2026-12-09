//
// Created by Monika on 12.11.2026.
//

#include <Graphics/SRSL/CodeGen/WGSLGenerator.h>
#include <Graphics/SRSL/Shader.h>
#include <Graphics/SRSL/ShaderVariables.h>
#include <Graphics/SRSL/CodeGen/WGSLDetail.h>

namespace SR_SRSL_NS {
    SR_UTILS_NS::String WGSLGenerator::GenerateUniforms(const SRSLShader* pShader) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        m_fieldToQualified.clear();

        auto&& registerQualified = [this](SR_UTILS_NS::StringView blockVarName, SR_UTILS_NS::StringView fieldName) {
            auto&& qualifiedName = m_fieldToQualified[fieldName];
            qualifiedName = SR_UTILS_NS::String(&m_scratch);
            qualifiedName.reserve(blockVarName.size() + 2 + fieldName.size());
            CodeGenDetail::Append(qualifiedName, blockVarName, ".");
            WGSLDetail::AppendIdentifier(qualifiedName, fieldName);
        };

        // ---- Uniform Blocks → @group(0) @binding(N) var<uniform> Name : StructName; ----
        for (auto&& [name, uniformBlock] : pShader->GetUniformBlocks()) {
            SR_UTILS_NS::String structName;
            structName.reserve(name.size() + 2);
            CodeGenDetail::Append(structName, name.ToStringView(), "_t");
            CodeGenDetail::Append(code, "struct ", structName, " {\n");
            for (auto&& field : uniformBlock.fields) {
                SR_UTILS_NS::StringView fieldType = GetResourceType(field.type);
                if (fieldType.empty()) {
                    continue;
                }
                SR_UTILS_NS::FormatTo(code, "\t// ({} bytes) {}\n", field.size, field.isPublic ? "public" : "private");
                SR_UTILS_NS::FormatTo(code, "\t{} : {},\n", WGSLDetail::SafeIdentifier(field.name.ToStringView()), fieldType);
                registerQualified(name.ToStringView(), field.name.ToStringView());
            }
            code += "};\n";
            SR_UTILS_NS::FormatTo(code, "@group(0) @binding({}) var<uniform> {} : {};\n\n",
                uniformBlock.binding, name.ToStringView(), structName);
        }

        // ---- SSBO Blocks → struct StorageBuffer_<Name> + var<storage> ----
        for (auto&& [name, ssboBlock] : pShader->GetSSBOBlocks()) {
            SR_UTILS_NS::StringView accessMode = "read_write";
            if (ssboBlock.isReadOnly.has_value()) {
                accessMode = ssboBlock.isReadOnly.value() ? "read" : "read_write";
            }

            const SR_UTILS_NS::StringView blockVarName = name.ToStringView();
            SR_UTILS_NS::String structName;
            structName.reserve(14 + blockVarName.size());
            CodeGenDetail::Append(structName, "StorageBuffer_", blockVarName);

            CodeGenDetail::Append(code, "struct ", structName, " {\n");

            /// массив без размера допустим только последним полем структуры
            static constexpr bool passes[] = { false, true };
            for (const bool isRuntimeArrayPass : passes) {
                for (auto&& field : ssboBlock.fields) {
                    auto&& dimensions = DescribeType(field.type, pShader->GetAnalyzedTree()).dimensions;
                    const bool isRuntimeArray = !dimensions.empty() && dimensions.front() == 0;
                    if (isRuntimeArray != isRuntimeArrayPass) {
                        continue;
                    }

                    SR_UTILS_NS::StringView fieldType = GetResourceType(field.type);
                    if (fieldType.empty()) {
                        continue;
                    }

                    SR_UTILS_NS::String atomicType;
                    if (m_atomicFields.count(SR_UTILS_NS::String(field.name)) > 0) {
                        SR_UTILS_NS::String elementType;
                        CodeGenDetail::Append(elementType, "atomic<", WGSLDetail::GenerateType(DescribeType(field.type, pShader->GetAnalyzedTree()).base), ">");
                        atomicType = WGSLDetail::ToWGSLArrayType(elementType, dimensions);
                        fieldType = atomicType;
                    }

                    SR_UTILS_NS::FormatTo(code, "\t{} : {},\n", WGSLDetail::SafeIdentifier(field.name.ToStringView()), fieldType);
                    registerQualified(blockVarName, field.name.ToStringView());
                }
            }

            code += "};\n";
            SR_UTILS_NS::FormatTo(code, "@group(0) @binding({}) var<storage, {}> {} : {};\n\n",
                ssboBlock.binding, accessMode, blockVarName, structName);
        }

        // ---- Samplers → @group(1) @binding(N) var tex : texture_2d<f32> + sampler ----
        uint32_t samplerBinding = 0;
        for (auto&& [name, sampler] : pShader->GetSamplers()) {
            /// Размерность обязана совпадать с той, что бэкенд объявляет в layout'е,
            /// поэтому берется из общего маппинга (см. SamplerDimensionFromTypeName)
            SR_UTILS_NS::StringView wgslTextureType = "texture_2d<f32>";
            switch (SamplerDimensionFromTypeName(sampler.type.ToStringView())) {
                case SamplerDimension::Texture3D:
                    wgslTextureType = "texture_3d<f32>";
                    break;
                case SamplerDimension::TextureCube:
                    wgslTextureType = "texture_cube<f32>";
                    break;
                case SamplerDimension::Texture2DArray:
                    wgslTextureType = "texture_2d_array<f32>";
                    break;
                case SamplerDimension::Texture2DArrayDepth:
                    wgslTextureType = "texture_depth_2d_array";
                    break;
                case SamplerDimension::Texture2DShadow:
                    wgslTextureType = "texture_depth_2d";
                    break;
                default:
                    break;
            }

            SR_UTILS_NS::FormatTo(code, "@group(1) @binding({}) var {} : {};\n", samplerBinding * 2, name.ToStringView(), wgslTextureType);
            SR_UTILS_NS::FormatTo(code, "@group(1) @binding({}) var {}_sampler : sampler;\n\n", samplerBinding * 2 + 1, name.ToStringView());
            ++samplerBinding;
        }

        // ---- Push constants → emulated as @group(2) @binding(0) var<uniform> _pushConstants : PushConstants_t ----
        if (!pShader->GetPushConstants().fields.empty()) {
            code += "struct PushConstants_t {\n";
            for (auto&& field : pShader->GetPushConstants().fields) {
                const SR_UTILS_NS::StringView typeName = GetResourceType(field.type);
                if (typeName.empty()) {
                    continue;
                }
                SR_UTILS_NS::FormatTo(code, "\t{} : {},\n", WGSLDetail::SafeIdentifier(field.name.ToStringView()), typeName);
                registerQualified("_pushConstants", field.name.ToStringView());
            }
            code += "};\n";
            code += "@group(2) @binding(0) var<uniform> _pushConstants : PushConstants_t;\n\n";
        }

        return code;
    }

    SR_UTILS_NS::String WGSLGenerator::GetVariableType(const SRSLVariable* pVariable) const {
        if (!pVariable || !pVariable->pType) {
            return { };
        }

        auto&& pTree = m_pCurrentShader ? m_pCurrentShader->GetAnalyzedTree() : nullptr;

        m_tmpBuffer.clear();
        const SR_UTILS_NS::StringView rawType = KeepText(pVariable->pType->ToString(0, m_tmpBuffer));
        auto&& description = DescribeType(rawType, pTree);
        const SR_UTILS_NS::String baseType(WGSLDetail::GenerateType(description.base));
        if (baseType.empty()) {
            return { };
        }

        const auto dimensions = pVariable->pName && pVariable->pName->isArray
            ? SRSLTypeInfo::Instance().GetDimension(pVariable->pName, pTree)
            : description.dimensions;

        if (dimensions.empty()) {
            return baseType;
        }

        return WGSLDetail::ToWGSLArrayType(baseType, dimensions);
    }

    void WGSLGenerator::CollectFunctionNames(const SRSLShader* pShader) const {
        m_functionNames.clear();

        SR_UTILS_NS::Map<SR_UTILS_NS::String, uint32_t> overloads;

        for (auto&& pUnit : pShader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
            auto&& pFunction = dynamic_cast<const SRSLFunction*>(pUnit);
            if (!pFunction || !pFunction->pName) {
                continue;
            }

            const SR_UTILS_NS::String name(pFunction->GetName());
            auto&& index = overloads[name];

            SR_UTILS_NS::String uniqueName = WGSLDetail::SafeIdentifier(pFunction->GetName());
            if (index > 0) {
                SR_UTILS_NS::FormatTo(uniqueName, "_sr_overload{}", index);
            }
            ++index;

            m_functionNames[pFunction] = uniqueName;
        }
    }

    SR_UTILS_NS::StringView WGSLGenerator::GetFunctionName(const SRSLFunction* pFunction) const {
        auto&& it = m_functionNames.find(pFunction);
        if (it != m_functionNames.end()) {
            return it->second;
        }
        return pFunction->GetName();
    }

    bool WGSLGenerator::IsUsedInStage(const SRSLShader* pShader, ShaderStage stage, SR_UTILS_NS::StringView name) const {
        auto&& pFunction = pShader->GetUseStack()->FindFunction(SR_SRSL_ENTRY_POINTS.at(stage));
        return pFunction && pFunction->IsVariableUsed(name);
    }

    bool WGSLGenerator::IsUsedAnywhere(const SRSLShader* pShader, SR_UTILS_NS::StringView name) const {
        return pShader->GetUseStack()->IsVariableUsedInEntryPoints(name);
    }

    bool WGSLGenerator::IsMutableGlobal(const SRSLVariable* pVariable) {
        if (!pVariable || pVariable->pDecorators || !pVariable->pType || !pVariable->pName) {
            return false;
        }
        return !IsShaderSetting(pVariable->pType->token);
    }

    SR_UTILS_NS::Vector<const SRSLVariable*> WGSLGenerator::CollectUsedConstants(const SRSLShader* pShader) const {
        SR_UTILS_NS::Vector<const SRSLVariable*> constants;
        for (auto&& pUnit : pShader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
            auto&& pVariable = dynamic_cast<const SRSLVariable*>(pUnit);
            if (pVariable && pVariable->pDecorators && pVariable->pDecorators->Find("const") && !pVariable->pDecorators->Find("uniform")) {
                constants.emplace_back(pVariable);
            }
        }

        SR_UTILS_NS::Vector<bool> isUsed;
        isUsed.reserve(constants.size());
        for (auto&& pConstant : constants) {
            isUsed.emplace_back(IsUsedAnywhere(pShader, pConstant->pName->GetAsName()));
        }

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

        SR_UTILS_NS::Vector<const SRSLVariable*> usedConstants;
        for (SR_UTILS_NS::SizeType i = 0; i < constants.size(); ++i) {
            if (isUsed[i]) {
                usedConstants.emplace_back(constants[i]);
            }
        }

        return usedConstants;
    }

    SR_UTILS_NS::String WGSLGenerator::GenerateConstants(const SRSLShader* pShader) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        for (auto&& pConstant : CollectUsedConstants(pShader)) {
            if (!pConstant->pExpr) {
                continue;
            }

            const SR_UTILS_NS::String typeName = GetVariableType(pConstant);
            if (typeName.empty()) {
                continue;
            }

            auto&& pName = pConstant->pName->isArray && !pConstant->pName->args.empty() ? pConstant->pName->args[0] : pConstant->pName;
            code += "const ";
            WGSLDetail::AppendIdentifier(code, pName->GetAsName());
            CodeGenDetail::Append(code, " : ", typeName, " = ");
            AppendInitializer(code, pConstant->pExpr, typeName);
            code += ";\n";
        }

        return code;
    }

    SR_UTILS_NS::String WGSLGenerator::GenerateModuleVariables(const SRSLShader* pShader) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        auto&& vertexLayoutDescriptions = pShader->GetCreateInfo().vertexLayoutDescriptions;

        /// атрибуты, которых нет в layout меша, читаются как ноль
        CodeGenDetail::ForEachVertexAttribute([&](SR_UTILS_NS::VertexAttribute attribute) {
            const SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(attribute);
            if (vertexLayoutDescriptions.Find(attribute) || !IsUsedAnywhere(pShader, attributeName)) {
                return;
            }

            for (auto&& [sharedName, pVariable] : pShader->GetShared()) {
                if (sharedName == attributeName) {
                    return;
                }
            }

            SR_UTILS_NS::VertexAttributeFormat format;
            uint8_t count = 0;
            CodeGenDetail::GetDefaultVertexAttributeFormat(attribute, pShader->GetType(), format, count);
            const SR_UTILS_NS::StringView type = WGSLDetail::VertexAttributeFormatToString(format, count);
            SR_UTILS_NS::FormatTo(code, "var<private> {} : {};\n", attributeName, type);
            RegisterVariableType(attributeName, type);
        });

        struct BuiltInVariable {
            SR_UTILS_NS::StringView name;
            SR_UTILS_NS::StringView alias;
            SR_UTILS_NS::StringView type;
        };

        static constexpr BuiltInVariable builtIns[] = {
            { "OUT_POSITION", "gl_Position", "vec4<f32>" },
            { "VERTEX_INDEX", "gl_VertexIndex", "i32" },
            { "INSTANCE_INDEX", "gl_InstanceIndex", "i32" },
            { "GLOBAL_INVOCATION_ID", "gl_GlobalInvocationID", "vec3<u32>" },
            { "WORK_GROUP_ID", "gl_WorkGroupID", "vec3<u32>" },
            { "NUM_WORK_GROUPS", "gl_NumWorkGroups", "vec3<u32>" },
            { "LOCAL_INVOCATION_ID", "gl_LocalInvocationID", "vec3<u32>" },
            { "LOCAL_INVOCATION_INDEX", "gl_LocalInvocationIndex", "u32" },
            { "FRAG_DEPTH", "gl_FragDepth", "f32" },
            { "_sr_point_size", "gl_PointSize", "f32" },
        };

        for (auto&& builtIn : builtIns) {
            if (!IsUsedAnywhere(pShader, builtIn.name) && !IsUsedAnywhere(pShader, builtIn.alias)) {
                continue;
            }

            SR_UTILS_NS::FormatTo(code, "var<private> {} : {};\n", builtIn.name, builtIn.type);
            RegisterVariableType(builtIn.name, builtIn.type);
            RegisterVariableType(builtIn.alias, builtIn.type);
        }

        for (auto&& layer : SR_SRSL_DEFAULT_OUT_LAYERS) {
            if (IsUsedInStage(pShader, ShaderStage::Fragment, layer)) {
                SR_UTILS_NS::FormatTo(code, "var<private> {} : vec4<f32>;\n", layer);
                RegisterVariableType(layer, "vec4<f32>");
            }
        }

        for (auto&& pUnit : pShader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
            auto&& pVariable = dynamic_cast<const SRSLVariable*>(pUnit);
            if (!IsMutableGlobal(pVariable) || !IsUsedAnywhere(pShader, pVariable->pName->GetAsName())) {
                continue;
            }

            const SR_UTILS_NS::String type = GetVariableType(pVariable);
            if (type.empty()) {
                continue;
            }

            code += "var<private> ";
            WGSLDetail::AppendIdentifier(code, pVariable->pName->GetAsName());
            CodeGenDetail::Append(code, " : ", type, ";\n");
            RegisterVariableType(KeepText(pVariable->pName->GetAsName()), KeepText(type));
        }

        if (!code.empty()) {
            code += "\n";
        }

        return code;
    }

    SR_UTILS_NS::String WGSLGenerator::GenerateMutableGlobalsInit(const SRSLShader* pShader, ShaderStage stage) const {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        /// инициализатор глобальной переменной выполняется в каждой точке входа, которая ее использует
        for (auto&& pUnit : pShader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
            auto&& pVariable = dynamic_cast<const SRSLVariable*>(pUnit);
            if (!IsMutableGlobal(pVariable) || !pVariable->pExpr || !IsUsedInStage(pShader, stage, pVariable->pName->GetAsName())) {
                continue;
            }

            code += GenerateTab(1);
            WGSLDetail::AppendIdentifier(code, pVariable->pName->GetAsName());
            code += " = ";
            AppendInitializer(code, pVariable->pExpr, GetVariableType(pVariable));
            code += ";\n";
        }

        return code;
    }
}
