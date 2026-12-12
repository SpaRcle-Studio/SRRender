//
// Created by Monika on 12.11.2026.
//

#include <Graphics/SRSL/CodeGen/WGSLGenerator.h>
#include <Graphics/SRSL/Shader.h>
#include <Graphics/SRSL/ShaderVariables.h>
#include <Graphics/SRSL/CodeGen/WGSLDetail.h>

namespace SR_SRSL_NS {
    SR_UTILS_NS::String WGSLGenerator::GenerateDependencies(const SRSLShader* pShader, ShaderStage stage) {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;

        auto&& entryPoint = SR_SRSL_ENTRY_POINTS.at(stage);

        // Emit shared workgroup variables (only for compute stage)
        if (stage == ShaderStage::Compute) {
            if (auto&& pFunctionCallStack = pShader->GetUseStack()->FindFunction(entryPoint)) {
                for (auto&& [name, pVariable] : pShader->GetSharedWorkgroup()) {
                    if (!pFunctionCallStack->IsVariableUsed(name)) {
                        continue;
                    }
                    if (pVariable->pType) {
                        // Get the raw SRSL type string (may include e.g. "float[256]")
                        m_tmpBuffer.clear();
                        SR_UTILS_NS::String rawType = SR_UTILS_NS::String(pVariable->pType->ToString(0, m_tmpBuffer));
                        // GetTypeName strips array brackets → returns base type ("float")
                        SR_UTILS_NS::String strippedType = DescribeType(rawType, pShader->GetAnalyzedTree()).base;
                        SR_UTILS_NS::String baseType = WGSLDetail::GenerateType(strippedType.empty() ? rawType : strippedType);
                        // Get dimensions using the raw SRSL type string
                        auto dims = DescribeType(rawType, pShader->GetAnalyzedTree()).dimensions;
                        SR_UTILS_NS::String varType = WGSLDetail::ToWGSLArrayType(baseType, dims);
                        if (!varType.empty()) {
                            SR_UTILS_NS::FormatTo(code, "var<workgroup> {} : {};\n", name.ToStringView(), varType);
                        }
                    }
                }
            }
        }

        if (auto&& pFunctionCallStack = pShader->GetUseStack()->FindFunction(entryPoint)) {
            for (auto&& pUnit : pShader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
                if (auto&& pFunction = dynamic_cast<SRSLFunction*>(pUnit)) {
                    if (!pFunctionCallStack->IsFunctionUsed(pFunction->pName->token)) {
                        continue;
                    }
                    // Skip the entry point itself — it's emitted by GenerateVertex/Fragment/ComputeStage
                    if (pFunction->GetName() == entryPoint) {
                        continue;
                    }

                    if (m_emittedFunctions.insert(pFunction).second) {
                        AppendFunctionBody(code, pFunction, 0);
                        code += "\n\n";
                    }
                }
            }
        }

        return code;
    }

    SR_UTILS_NS::String WGSLGenerator::GenerateVertexStage(const SRSLShader* pShader) {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String resultCode;
        SR_UTILS_NS::String preArgs;
        SR_UTILS_NS::String preCode;
        SR_UTILS_NS::String postCode;


        auto&& entryPoint = SR_SRSL_ENTRY_POINTS.at(ShaderStage::Vertex);
        auto&& pStageFunction = pShader->GetAnalyzedTree()->pLexicalTree->FindFunction(entryPoint);
        auto&& pUseStackFunction = pShader->GetUseStack()->FindFunction(entryPoint);
        if (!pStageFunction || !pUseStackFunction) {
            return { };
        }

        /// неявный LOD (производные) доступен только во fragment-стадии
        const bool previousForceExplicitLod = m_forceExplicitTextureLod;
        m_forceExplicitTextureLod = true;

        resultCode = GenerateDependencies(pShader, ShaderStage::Vertex);

        const bool isOutPositionUsed = pUseStackFunction->IsVariableUsed("OUT_POSITION") || pUseStackFunction->IsVariableUsed("gl_Position");
        const bool isVertexIndexUsed = IsUsedAnywhere(pShader, "VERTEX_INDEX") || IsUsedAnywhere(pShader, "gl_VertexIndex");
        const bool isInstanceIndexUsed = IsUsedAnywhere(pShader, "INSTANCE_INDEX") || IsUsedAnywhere(pShader, "gl_InstanceIndex");
        const bool isVertexIndexInFragment = IsUsedInStage(pShader, ShaderStage::Fragment, "VERTEX_INDEX") || IsUsedInStage(pShader, ShaderStage::Fragment, "gl_VertexIndex");

        preCode += GenerateTab(1);
        preCode += "var vsOut : VertexOutput;\n";

        auto&& vertexLayoutDescriptions = pShader->GetCreateInfo().vertexLayoutDescriptions;
        if (vertexLayoutDescriptions.GetAttributesCount() > 0) {
            preArgs += "input : VertexInput";
        }

        vertexLayoutDescriptions.ForEachAttribute([&](const SR_UTILS_NS::VertexAttributeDescription& vertexAttribute, uint32_t) {
            SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(vertexAttribute.attribute);
            SR_UTILS_NS::FormatTo(preCode, "{}{} = input.{}_INPUT;\n", GenerateTab(1), attributeName, attributeName);
        });

        if (isVertexIndexUsed) {
            preCode += GenerateTab(1);
            preCode += "VERTEX_INDEX = i32(vertexIndex);\n";
            if (!preArgs.empty()) {
                preArgs += ", ";
            }
            preArgs += "@builtin(vertex_index) vertexIndex : u32";
        }

        if (isInstanceIndexUsed) {
            preCode += GenerateTab(1);
            preCode += "INSTANCE_INDEX = i32(instanceIndex);\n";
            if (!preArgs.empty()) {
                preArgs += ", ";
            }
            preArgs += "@builtin(instance_index) instanceIndex : u32";
        }

        preCode += GenerateMutableGlobalsInit(pShader, ShaderStage::Vertex);

        if (isOutPositionUsed) {
            if (pShader->GetType() == ShaderType::PostProcessing) {
                postCode += GenerateTab(1);
                postCode += "OUT_POSITION.y = -OUT_POSITION.y;\n";
            }
            postCode += GenerateTab(1);
            postCode += "vsOut.position = OUT_POSITION;\n";
        }
        else if (vertexLayoutDescriptions.Find(SR_UTILS_NS::VertexAttribute::Position)) {
            postCode += GenerateTab(1);
            postCode += "vsOut.position = vec4<f32>(VERTEX, 1.0);\n";
        }

        // Copy vertex attributes into vsOut
        vertexLayoutDescriptions.ForEachAttribute([&](const SR_UTILS_NS::VertexAttributeDescription& vertexAttribute, uint32_t) {
            SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(vertexAttribute.attribute);
            SR_UTILS_NS::FormatTo(postCode, "{}vsOut.{} = {};\n", GenerateTab(1), attributeName, attributeName);
        });

        // Copy shared vars into vsOut for interpolation to fragment (using _s_ prefix to avoid name clash)
        for (auto&& [name, pVariable] : pShader->GetShared()) {
            const SR_UTILS_NS::StringView typeName = GetSharedVariableType(pShader, pVariable);
            if (typeName.empty()) {
                continue;
            }
            /// Матрицы передаются постолбцово — WGSL не разрешает матрицы в межстадийном интерфейсе
            if (const uint32_t columns = WGSLDetail::MatrixColumns(typeName)) {
                for (uint32_t column = 0; column < columns; ++column) {
                    SR_UTILS_NS::FormatTo(postCode, "{}vsOut._s_{}_{} = {}[{}];\n", GenerateTab(1), name.ToStringView(), column, name.ToStringView(), column);
                }
            }
            else {
                SR_UTILS_NS::FormatTo(postCode, "{}vsOut._s_{} = {};\n", GenerateTab(1), name.ToStringView(), name.ToStringView());
            }
        }

        if (isVertexIndexInFragment) {
            postCode += GenerateTab(1);
            postCode += "vsOut._sr_vertex_index = VERTEX_INDEX;\n";
        }

        postCode += GenerateTab(1);
        postCode += "return vsOut;\n";

        resultCode += "@vertex\n";

        static const SR_UTILS_NS::String vertexOutputId = "VertexOutput";
        AppendFunction(resultCode, pStageFunction, 0, preArgs, preCode, postCode, vertexOutputId);

        m_forceExplicitTextureLod = previousForceExplicitLod;

        return resultCode;
    }

    SR_UTILS_NS::String WGSLGenerator::GenerateFragmentStage(const SRSLShader* pShader) {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;
        SR_UTILS_NS::String preCode;
        SR_UTILS_NS::String postCode;


        auto&& entryPoint = SR_SRSL_ENTRY_POINTS.at(ShaderStage::Fragment);
        auto&& pStageFunction = pShader->GetAnalyzedTree()->pLexicalTree->FindFunction(entryPoint);
        auto&& pUseStackFunction = pShader->GetUseStack()->FindFunction(entryPoint);
        if (!pStageFunction || !pUseStackFunction) {
            return { };
        }

        const bool isColorPassDefined = pShader->IsMacroDefined(SHADER_MACRO_SR_DEFINE_COLOR_PASS);
        const bool isDepthOnlyPass = pShader->IsMacroDefined(SHADER_MACRO_SR_DEFINE_CASCADED_SHADOW_MAP_PASS)
            || pShader->IsMacroDefined(SHADER_MACRO_SR_DEFINE_DEPTH_PREPASS);
        const bool isColorUsed = isColorPassDefined || pUseStackFunction->IsVariableUsed("COLOR");
        const bool isFragCoordUsed = pUseStackFunction->IsVariableUsed("FRAG_COORD") || pUseStackFunction->IsVariableUsed("gl_FragCoord");
        const bool isFragDepthUsed = pUseStackFunction->IsVariableUsed("FRAG_DEPTH") || pUseStackFunction->IsVariableUsed("gl_FragDepth");
        const bool isVertexIndexUsed = pUseStackFunction->IsVariableUsed("VERTEX_INDEX") || pUseStackFunction->IsVariableUsed("gl_VertexIndex");

        code = GenerateDependencies(pShader, ShaderStage::Fragment);

        // Fragment input: vertex output interpolants
        SR_UTILS_NS::String fragArgs;
        auto&& vertexLayoutDescriptions = pShader->GetCreateInfo().vertexLayoutDescriptions;
        auto&& sharedVarsF = pShader->GetShared();
        const bool needsFsIn = vertexLayoutDescriptions.GetAttributesCount() > 0
                            || isFragCoordUsed
                            || isFragDepthUsed
                            || isVertexIndexUsed
                            || !sharedVarsF.empty();
        if (needsFsIn) {
            fragArgs = "fsIn : VertexOutput";
        }

        /// FRAG_COORD читают и вспомогательные функции, поэтому это модульная переменная, а не локальная
        if (isFragCoordUsed) {
            preCode += GenerateTab(1);
            preCode += "FRAG_COORD = fsIn.position;\n\n";
        }

        if (isFragDepthUsed) {
            preCode += GenerateTab(1);
            preCode += "FRAG_DEPTH = fsIn.position.z;\n";
        }

        if (isVertexIndexUsed) {
            preCode += GenerateTab(1);
            preCode += "VERTEX_INDEX = fsIn._sr_vertex_index;\n";
        }

        preCode += GenerateMutableGlobalsInit(pShader, ShaderStage::Fragment);

        // Copy vertex interpolants into private vars
        vertexLayoutDescriptions.ForEachAttribute([&](const SR_UTILS_NS::VertexAttributeDescription& vertexAttribute, uint32_t) {
            SR_UTILS_NS::StringView attributeName = SR_UTILS_NS::VertexAttributeToName(vertexAttribute.attribute);
            SR_UTILS_NS::FormatTo(preCode, "{}{} = fsIn.{};\n", GenerateTab(1), attributeName, attributeName);
        });

        // Copy shared (inter-stage) interpolants into private vars (using _s_ prefix from VertexOutput)
        for (auto&& [name, pVariable] : sharedVarsF) {
            const SR_UTILS_NS::StringView typeName = GetSharedVariableType(pShader, pVariable);
            if (typeName.empty()) {
                continue;
            }
            /// Матрица собирается обратно из столбцов
            if (const uint32_t columns = WGSLDetail::MatrixColumns(typeName)) {
                SR_UTILS_NS::FormatTo(preCode, "{}{} = {}(", GenerateTab(1), name.ToStringView(), typeName);
                for (uint32_t column = 0; column < columns; ++column) {
                    SR_UTILS_NS::FormatTo(preCode, "{}fsIn._s_{}_{}", column > 0 ? ", " : "", name.ToStringView(), column);
                }
                preCode += ");\n";
            }
            else {
                SR_UTILS_NS::FormatTo(preCode, "{}{} = fsIn._s_{};\n", GenerateTab(1), name.ToStringView(), name.ToStringView());
            }
        }

        uint64_t outLocation = 0;
        for (auto&& layer : SR_SRSL_DEFAULT_OUT_LAYERS) {
            const bool isNeedMain = layer == SR_SRSL_MAIN_OUT_LAYER && isColorUsed;
            if (isNeedMain && !pUseStackFunction->IsVariableUsed(layer)) {
                preCode += GenerateTab(1);
                SR_UTILS_NS::FormatTo(preCode, "var {} : vec4<f32>; /// location {}\n", layer, outLocation);
            }
            ++outLocation;
        }

        bool hasFragmentOutput = isFragDepthUsed;
        for (auto&& macro : SR_SRSL_DEFAULT_OUT_LAYERS_USE_MACRO) {
            hasFragmentOutput = hasFragmentOutput || pShader->IsMacroDefined(macro);
        }
        if (hasFragmentOutput) {
            preCode += GenerateTab(1);
            preCode += "var fsOut : FragmentOutput;\n";
        }

        if (isColorUsed) {
            postCode += GenerateTab(1);
            postCode += SR_SRSL_MAIN_OUT_LAYER;
            postCode += " = COLOR;\n";
        }

        // Color buffer pass code
        if (isColorPassDefined) {
            const bool discardExists = pShader->GetAnalyzedTree()->pLexicalTree->FindFunction("fragment_color_buffer_discard") != nullptr;
            if (discardExists) {
                postCode += GenerateTab(1);
                postCode += "fragment_color_buffer_discard();\n";
            }
            preCode += GenerateTab(1);
            auto&& qualified = m_fieldToQualified.find(SHADER_PC_COLOR_BUFFER_VALUE.ToStringView());
            if (qualified != m_fieldToQualified.end()) {
                SR_UTILS_NS::FormatTo(preCode, "COLOR = vec4<f32>({}, 1.0);\n", qualified->second);
            }
            else {
                SR_UTILS_NS::FormatTo(preCode, "COLOR = vec4<f32>({}, 1.0);\n", SHADER_PC_COLOR_BUFFER_VALUE);
            }
        }
        else if (isDepthOnlyPass) {
            const bool discardExists = pShader->GetAnalyzedTree()->pLexicalTree->FindFunction("fragment_depth_buffer_discard") != nullptr;
            if (discardExists) {
                postCode += GenerateTab(1);
                postCode += "fragment_depth_buffer_discard();\n";
            }
        }

        if (hasFragmentOutput) {
            outLocation = 0;
            for (auto&& layer : SR_SRSL_DEFAULT_OUT_LAYERS) {
                const bool isNeedMain = layer == SR_SRSL_MAIN_OUT_LAYER && isColorUsed;
                if (isNeedMain || pUseStackFunction->IsVariableUsed(layer)) {
                    if (pShader->IsMacroDefined(SR_SRSL_DEFAULT_OUT_LAYERS_USE_MACRO[outLocation])) {
                        postCode += GenerateTab(1);
                        SR_UTILS_NS::FormatTo(postCode, "fsOut.{} = {};\n", layer, layer);
                    }
                }
                ++outLocation;
            }

            if (isFragDepthUsed) {
                postCode += GenerateTab(1);
                postCode += "fsOut._sr_frag_depth = FRAG_DEPTH;\n";
            }

            postCode += GenerateTab(1);
            postCode += "return fsOut;\n";
        }

        code += "@fragment\n";
        static const SR_UTILS_NS::String fragmentOutputId = "FragmentOutput";
        AppendFunction(code, pStageFunction, 0, fragArgs, preCode, postCode,
            hasFragmentOutput ? SR_UTILS_NS::StringView(fragmentOutputId) : SR_UTILS_NS::StringView());

        return code;
    }

    SR_UTILS_NS::String WGSLGenerator::GenerateComputeStage(const SRSLShader* pShader) {
        SR_TRACY_ZONE;
        SR_UTILS_NS::String code;
        SR_UTILS_NS::String preCode;
        SR_UTILS_NS::String preArgs;


        auto&& entryPoint = SR_SRSL_ENTRY_POINTS.at(ShaderStage::Compute);
        auto&& pStageFunction = pShader->GetAnalyzedTree()->pLexicalTree->FindFunction(entryPoint);
        auto&& pUseStackFunction = pShader->GetUseStack()->FindFunction(entryPoint);
        if (!pStageFunction || !pUseStackFunction) {
            return { };
        }

        preArgs = "@builtin(global_invocation_id) global_id : vec3<u32>, "
                  "@builtin(workgroup_id) workgroup_id : vec3<u32>, "
                  "@builtin(num_workgroups) num_workgroups : vec3<u32>, "
                  "@builtin(local_invocation_id) local_id : vec3<u32>, "
                  "@builtin(local_invocation_index) local_index : u32";

        struct ComputeBuiltIn {
            SR_UTILS_NS::StringView name;
            SR_UTILS_NS::StringView alias;
            SR_UTILS_NS::StringView source;
        };

        static constexpr ComputeBuiltIn builtIns[] = {
            { "GLOBAL_INVOCATION_ID", "gl_GlobalInvocationID", "global_id" },
            { "WORK_GROUP_ID", "gl_WorkGroupID", "workgroup_id" },
            { "NUM_WORK_GROUPS", "gl_NumWorkGroups", "num_workgroups" },
            { "LOCAL_INVOCATION_ID", "gl_LocalInvocationID", "local_id" },
            { "LOCAL_INVOCATION_INDEX", "gl_LocalInvocationIndex", "local_index" },
        };

        /// встроенные значения - модульные переменные, их читают и вспомогательные функции
        for (auto&& builtIn : builtIns) {
            if (pUseStackFunction->IsVariableUsed(builtIn.name) || pUseStackFunction->IsVariableUsed(builtIn.alias)) {
                SR_UTILS_NS::FormatTo(preCode, "{}{} = {};\n", GenerateTab(1), builtIn.name, builtIn.source);
            }
        }

        preCode += GenerateMutableGlobalsInit(pShader, ShaderStage::Compute);

        // Emit @workgroup_size decorator
        auto&& computeGroupSize = pShader->GetComputeWorkGroupSize();
        SR_UTILS_NS::String workgroupDecorator;
        workgroupDecorator.reserve(96);
        SR_UTILS_NS::FormatTo(workgroupDecorator, "@compute @workgroup_size({}, {}, {})\n",
            computeGroupSize.x, computeGroupSize.y, computeGroupSize.z);

        // Check for THREADS decorator on the compute function
        if (pStageFunction->pDecorators) {
            auto&& threadsDecorator = pStageFunction->pDecorators->Find("THREADS");
            if (threadsDecorator && threadsDecorator->args.size() == 3) {
                workgroupDecorator.clear();
                SR_UTILS_NS::FormatTo(workgroupDecorator, "@compute @workgroup_size({}, {}, {})\n",
                    threadsDecorator->args[0]->token,
                    threadsDecorator->args[1]->token,
                    threadsDecorator->args[2]->token
                );
            }
        }

        const bool previousForceExplicitLod = m_forceExplicitTextureLod;
        m_forceExplicitTextureLod = true;

        code = GenerateDependencies(pShader, ShaderStage::Compute);
        code += workgroupDecorator;
        AppendFunction(code, pStageFunction, 0, preArgs, preCode);

        m_forceExplicitTextureLod = previousForceExplicitLod;

        return code;
    }
}
