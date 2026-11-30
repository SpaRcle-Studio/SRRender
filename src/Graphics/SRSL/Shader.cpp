//
// Created by Monika on 22.01.2023.
//

#include <Graphics/SRSL/Shader.h>
#include <Graphics/SRSL/PseudoCodeGenerator.h>
#include <Graphics/SRSL/GLSLCodeGenerator.h>
#include <Graphics/SRSL/WGSLCodeGenerator.h>
#include <Graphics/SRSL/AssignExpander.h>
#include <Graphics/SRSL/PreProcessor.h>
#include <Graphics/SRSL/LexicalAnalyzer.h>
#include <Graphics/SRSL/TypeInfo.h>
#include <Graphics/SRSL/ShaderVariables.h>

#include <Utils/Platform/Platform.h>
#include <Utils/Common/LexicalCast.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/FileSystem/VFS.h>
#include <Utils/Lexer/Lexer.h>
#include <Utils/Resources/ResourceManager.h>
#include <Utils/Debug.h>

namespace SR_SRSL_NS {
    void SRSLUniformBlock::Align(const SRSLAnalyzedTree* pAnalyzedTree) {
        SR_TRACY_ZONE;

        auto&& typeInfo = SRSLTypeInfo::Instance();

        auto&& pAllocator = &pAnalyzedTree->allocator;
        for (auto&& field : fields) {
            field.size = typeInfo.GetTypeSize(pAllocator, field.type, pAnalyzedTree);
            field.alignedSize = typeInfo.GetAlignedTypeSize(pAllocator, field.type, pAnalyzedTree);
            size += field.alignedSize;
        }

        std::sort(fields.begin(), fields.end(), [](const SRSLUniformBlock::Field& a, const SRSLUniformBlock::Field& b) -> bool {
            return a.size > b.size;
        });

        const uint32_t align = 16;
        if (size % align == 0) {
            return;
        }

        const uint32_t alignedSize = static_cast<uint32_t>(static_cast<float_t>((size + (align - 1)) / static_cast<float_t>(align))) * align;
        size = alignedSize;
    }

    SRSLShader::SRSLShader(SR_UTILS_NS::Path path)
        : Super(this, SR_UTILS_NS::SharedPtrPolicy::Automatic)
        , m_path(std::move(path))
    {
        //SRAssert(!m_path.ToStringView().starts_with("Resources"));
    }

    SRSLShader::~SRSLShader() {
        m_useStack.reset();
    }

    SRSLShader::Ptr SRSLShader::Load(SR_UTILS_NS::IAllocator* pAllocator, const SR_UTILS_NS::Path& path, const ShaderParams& params) {
        SR_TRACY_ZONE;

        if (SR_UTILS_NS::Debug::Instance().GetLevel() >= SR_UTILS_NS::Debug::Level::Full) {
            SR_LOG("SRSLShader::Load() : loading shader \"{}\"...", path);
        }

        if (!path.IsFile()) {
            SR_ERROR("SRSLShader::Load() : file not exists!\n\tPath: {}", path);
            return nullptr;
        }

        SRSLShader::Ptr pShader = new SRSLShader(path);
        pShader->m_params = params;
        pShader->m_pAllocator = pAllocator;

        SRSLPreProcessor::Includes includes;
        auto& mainFile = includes.emplace_back();
        mainFile.name = path.RemoveSubPath(CoreResLoader::GetResPath()).ToStringView();

        auto&& lexems = SR_UTILS_NS::Lexer::Instance().Parse(pAllocator, 512, path, mainFile.buffer, 0);
        if (lexems.empty()) {
            SR_ERROR("SRSLShader::Load() : failed to parse lexems!\n\tPath: {}", path);
            return nullptr;
        }

        auto&& [preProcessedLexems, preProcessResult] = SRSLPreProcessor::Instance().Process(pAllocator, std::move(lexems), includes, pShader->m_params);
        if (preProcessResult.HasErrors()) {
            SR_ERROR("SRSLShader::Load() : failed to pre-process shader!" + preProcessResult.ToString(includes));
            return nullptr;
        }

        auto&& [pAnalyzedTree, analyzeResult] = SR_SRSL_NS::SRSLLexicalAnalyzer::Instance().Analyze(pAllocator, preProcessedLexems);

        if (!pAnalyzedTree || analyzeResult.HasErrors()) {
            SR_ERROR("SRSLShader::Load() : failed to analyze shader!" + analyzeResult.ToString(includes));
            return nullptr;
        }

        pShader->m_analyzedTree = std::move(pAnalyzedTree);
        pShader->m_includes = std::move(includes);

        if (pShader->m_analyzedTree) {
            pShader->m_analyzedTree->PostProcess(params);
        }

        if (!pShader->Prepare()) {
            SR_ERROR("SRSLShader::Load() : failed to prepare shader!\n\tPath: {}", path);
            return nullptr;
        }

        if (!pShader->SaveCache()) {
            SR_WARN("SRSLShader::Load() : failed to save shader cache shader!\n\tPath: {}", path);
        }

        return pShader;
    }

    SR_UTILS_NS::Path SRSLShader::GetCachePath() const {
        auto&& cachedPath = SR_UTILS_NS::ResourceManager::Instance().GetCachePath().Concat("Shaders").Concat(m_path);
        return cachedPath.Concat(m_params.GetHashStr());
    }

    bool SRSLShader::IsCacheActual() const {
        return GetHash() == SR_UTILS_NS::FileSystem::ReadHashFromFile(GetCachePath().ConcatExt("hash"));
    }

    bool SRSLShader::IsCacheActual(ShaderLanguage shaderLanguage) const {
        auto&& cachedHash = SR_UTILS_NS::FileSystem::ReadHashFromFile(GetCachePath().ConcatExt("hash").ConcatExt(
                SR_UTILS_NS::EnumReflector::ToStringAtom(shaderLanguage)));
        return GetHash() == cachedHash;
    }

    uint64_t SRSLShader::GetHash() const {
        SR_TRACY_ZONE;

        uint64_t hash = 0;

        for (auto&& include : m_includes) {
            auto&& absPath = SR_UTILS_NS::ResourceManager::Instance().GetResPath().Concat(include.name);
            hash = SR_UTILS_NS::CombineTwoHashes(hash, absPath.GetFileHash());
        }

        return hash;
    }

    bool SRSLShader::SaveCache() const {
        SR_TRACY_ZONE;
        //SR_UTILS_NS::FileSystem::WriteHashToFile(GetCachePath().ConcatExt("hash"), GetHash());
        return true;
    }

    std::string SRSLShader::ToString(ShaderLanguage shaderLanguage) const {
        auto&& [result, stages] = GenerateStages(shaderLanguage);

        if (result.HasErrors()) {
            return "SRSLShader::ToStringAtom() : " + result.ToString(m_includes);
        }

        std::string code;

        for (auto&& [stage, stageCode] : stages) {
            code += "Stage[" + SR_UTILS_NS::String(SR_UTILS_NS::EnumReflector::ToStringAtom(stage)) + "] {\n" + stageCode + "\n}";
        }

        return code;
    }

    SRSLAnalyzedTree* SRSLShader::GetAnalyzedTree() const {
        return m_analyzedTree;
    }

    SRSLUseStack::Ptr SRSLShader::GetUseStack() const {
        return m_useStack;
    }

    bool SRSLShader::Prepare() {
        SR_TRACY_ZONE;

        m_useStack = SRSLRefAnalyzer::Instance().Analyze(m_analyzedTree, m_params);
        if (!m_useStack) {
            SR_ERROR("SRSLShader::Prepare() : failed to analyze shader refs!");
            return false;
        }

        if (!PrepareSettings()) {
            SR_ERROR("SRSLShader::Prepare() : failed to prepare shader settings!");
            return false;
        }

        if (!PrepareUniformBlocks()) {
            SR_ERROR("SRSLShader::Prepare() : failed to prepare shader uniform blocks!");
            return false;
        }

        if (!PrepareSamplers()) {
            SR_ERROR("SRSLShader::Prepare() : failed to prepare shader samplers!");
            return false;
        }

        if (!PrepareStages()) {
            SR_ERROR("SRSLShader::Prepare() : failed to prepare shader stages!");
            return false;
        }

        return true;
    }

    SR_SRSL_NS::ShaderType SRSLShader::GetType() const {
        return m_createInfo.shaderType;
    }

    //Vertices::VertexType SRSLShader::GetVertexType() const {
    //    if (m_createInfo.vertexType != Vertices::VertexType::Unknown) {
    //        return m_createInfo.vertexType;
    //    }

    //    switch (GetType()) {
    //        case ShaderType::Spatial:
    //        case ShaderType::SpatialCustom:
    //            return Vertices::VertexType::StaticMeshVertex;
    //        case ShaderType::Skinned:
    //            return Vertices::VertexType::SkinnedMeshVertex;
    //        case ShaderType::PostProcessing:
    //            return Vertices::VertexType::None;
    //        case ShaderType::Skybox:
    //        case ShaderType::Simple:
    //            return Vertices::VertexType::SimpleVertex;
    //        case ShaderType::Compute:
    //        case ShaderType::Canvas:
    //        case ShaderType::Line:
    //            return Vertices::VertexType::None;
    //        case ShaderType::Custom:
    //        case ShaderType::Particles:
    //        case ShaderType::Unknown:
    //        default:
    //            SRHalt0();
    //            return Vertices::VertexType::Unknown;
    //    }
    //}

    bool SRSLShader::PrepareSettings() {
        SR_TRACY_ZONE;

        m_createInfo.vertexLayoutDescriptions = m_params.GetVertexLayoutDescriptions();
        m_gLayerUsed = GetUseStack()->IsVariableUsed("gl_Layer");

        for (auto&& pUnit : m_analyzedTree->pLexicalTree->lexicalTree) {
            if (auto&& pVariable = dynamic_cast<SRSLVariable*>(pUnit)) {
                const auto& varName = pVariable->pType->token;
                const auto& varValue = pVariable->pName->token;

                if (varName == "ShaderType") {
                    m_createInfo.shaderType = SR_UTILS_NS::EnumReflector::FromString<SR_SRSL_NS::ShaderType>(varValue);
                }
                /// TODO: VERTICES
                //else if (varName == "VertexType") {
                //    m_createInfo.vertexType = SR_UTILS_NS::EnumReflector::FromString<Vertices::VertexType>(varValue);
                //}
                else if (varName == "PolygonMode") {
                    m_createInfo.polygonMode = SR_UTILS_NS::EnumReflector::FromString<PolygonMode>(varValue);
                }
                else if (varName == "CullMode") {
                    m_createInfo.cullMode = SR_UTILS_NS::EnumReflector::FromString<CullMode>(varValue);
                }
                else if (varName == "DepthCompare") {
                    m_createInfo.depthCompare = SR_UTILS_NS::EnumReflector::FromString<DepthCompare>(varValue);
                }
                else if (varName == "PrimitiveTopology") {
                    m_createInfo.primitiveTopology = SR_UTILS_NS::EnumReflector::FromString<PrimitiveTopology>(varValue);
                }
                else if (varName == "BlendEnabled") {
                    m_createInfo.blendEnabled = SR_UTILS_NS::LexicalCast<bool>(varValue);
                }
                else if (varName == "BlendMode") {
                    m_createInfo.blendMode = SR_UTILS_NS::EnumReflector::FromString<BlendMode>(varValue);
                }
                else if (varName == "AlphaCoverage") {
                    m_createInfo.alphaCoverage = SR_UTILS_NS::LexicalCast<bool>(varValue);
                }
                else if (varName == "DepthWrite") {
                    m_createInfo.depthWrite = SR_UTILS_NS::LexicalCast<bool>(varValue);
                }
                else if (varName == "DepthTest") {
                    m_createInfo.depthTest = SR_UTILS_NS::LexicalCast<bool>(varValue);
                }
            }
        }

        if (GetType() == ShaderType::Unknown) {
            SR_ERROR("SRSLShader::PrepareSettings() : shader type is not set!");
            return false;
        }

        return true;
    }

    bool SRSLShader::PrepareUniformBlocks() {
        SR_TRACY_ZONE;

        SR_UTILS_NS::String tmpBuffer(m_pAllocator);
        tmpBuffer.reserve(256);

        for (auto&& pUnit : m_analyzedTree->pLexicalTree->lexicalTree) {
            if (!pUnit || pUnit->GetLexicalUnitType() != LexicalUnitType::Variable) {
                continue;
            }
            auto&& pVariable = dynamic_cast<SRSLVariable*>(pUnit);
            if (!pVariable->pDecorators) {
                continue;
            }

            if (SR_SRSL_NS::IsSampler(pVariable->GetType())) {
                continue;
            }

            bool isUsed = m_useStack->IsVariableUsedInEntryPoints(pVariable->GetName());

            //if (pVariable->pDecorators->Find("noopt")) { /// not works
            //    isUsed = true;
            //}

            if (auto&& pDecorator = pVariable->pDecorators->Find("ssbo")) {
                SRSLUniformBlock::Field field;

                tmpBuffer.clear();
                field.name = pVariable->pName->ToString(0, tmpBuffer);
                tmpBuffer.clear();
                field.type = pVariable->pType->ToString(0, tmpBuffer);

                SRAssert(field.type != "[]");

                if (pDecorator->args.empty()) {
                    SR_ERROR("SRSLShader::PrepareUniformBlocks() : ssbo block name is not set!");
                    continue;
                }

                auto&& usedStages = m_useStack->IsVariableUsedInEntryPointsExt(field.name);

                SR_UTILS_NS::StringView blockName = pDecorator->args[0]->token;
                auto&& uniformBlock = m_ssboBlocks[blockName];

                uniformBlock.isCoherent = static_cast<bool>(pVariable->pDecorators->Find("coherent"));
                uniformBlock.isVolatile = static_cast<bool>(pVariable->pDecorators->Find("volatile"));
                uniformBlock.isRestrict = static_cast<bool>(pVariable->pDecorators->Find("restrict"));

                bool isReadOnly = static_cast<bool>(pVariable->pDecorators->Find("readonly"));
                bool isWriteOnly = static_cast<bool>(pVariable->pDecorators->Find("writeonly"));

                if (isReadOnly && isWriteOnly) {
                    SR_WARN("SRSLShader::PrepareUniformBlocks() : using 'readonly' and 'writeonly' on a SSBO block has no effects!"
                        "\n\tPath: {}\n\tSSBO name: {}", m_path, field.name
                    );
                }
                else {
                    if (isReadOnly) {
                        uniformBlock.isReadOnly = true;
                    }
                    else if (isWriteOnly) {
                        uniformBlock.isReadOnly = false;
                    }
                }

                uniformBlock.fields.emplace_back(field);
                uniformBlock.stages.insert(usedStages.begin(), usedStages.end());
                uniformBlock.hasUsage |= isUsed;
            }

            /// не добавляем в блок переменные, которые объявили и не используем
            if (!isUsed) {
                continue;
            }

            if (auto&& pDecorator = pVariable->pDecorators->Find("shared")) {
                tmpBuffer.clear();
                SR_UTILS_NS::StringAtom vaeName = pVariable->pName->ToString(0, tmpBuffer);

                if (pDecorator->args.empty()) {
                    if (std::find_if(m_shared.begin(), m_shared.end(), [vaeName](const auto& pair) -> bool {
                        return pair.first == vaeName;
                    }) != m_shared.end()) {
                        SR_ERROR("SRSLShader::PrepareUniformBlocks() : shared variable already exists! Name: {}", vaeName);
                        continue;
                    }
                    m_shared.emplace_back(vaeName, pVariable);
                }
                else if (pDecorator->args[0]->token == "workgroup") {
                    if (std::find_if(m_sharedWorkgroup.begin(), m_sharedWorkgroup.end(), [vaeName](const auto& pair) -> bool {
                        return pair.first == vaeName;
                    }) != m_sharedWorkgroup.end()) {
                        SR_ERROR("SRSLShader::PrepareUniformBlocks() : shared variable workgroup already exists! Name: {}", vaeName);
                        continue;
                    }
                    m_sharedWorkgroup.emplace_back(vaeName, pVariable);
                }
            }
            else if ((pDecorator = pVariable->pDecorators->Find("uniform"))) {
                SRSLUniformBlock::Field field;

                tmpBuffer.clear();
                field.name = pVariable->pName->ToString(0, tmpBuffer);
                tmpBuffer.clear();
                field.type = pVariable->pType->ToString(0, tmpBuffer);
                field.isPublic = bool(pVariable->pDecorators->Find("public"));
                field.defaultValue = EvalExpressionValue(pVariable->pExpr, pVariable->pType);

                std::string blockName;

                if (pDecorator->args.empty()) {
                    if (SR_SRSL_DEFAULT_SHARED_UNIFORMS.count(field.name) == 1) {
                        blockName = "SHARED";
                    }
                    else {
                        blockName = "BLOCK";
                    }
                }
                else {
                    blockName = pDecorator->args[0]->token;
                }

                auto&& usedStages = m_useStack->IsVariableUsedInEntryPointsExt(field.name);

                if (pVariable->pDecorators->Find("const")) {
                    m_pushConstants.fields.emplace_back(field);
                    m_pushConstants.stages.insert(usedStages.begin(), usedStages.end());
                    m_pushConstants.hasUsage = true;
                }
                else {
                    auto&& uniformBlock = m_uniformBlocks[blockName];
                    uniformBlock.fields.emplace_back(field);
                    uniformBlock.stages.insert(usedStages.begin(), usedStages.end());
                    uniformBlock.hasUsage = true;
                }
            }
            else if ((pDecorator = pVariable->pDecorators->Find("const"))) {
                m_constants[pVariable->pName->GetAsName()] = pVariable;
            }
        }

        /// remove unused ssbo blocks
        m_ssboBlocks.erase_if([](const auto& pair) -> bool {
            return !pair.second.hasUsage;
        });

        /// sort by type size from less to more
        std::sort(m_shared.begin(), m_shared.end(), [this, &tmpBuffer](const auto& a, const auto& b) -> bool {
            tmpBuffer.clear();
            const auto sizeA = SRSLTypeInfo::Instance().GetTypeSize(m_pAllocator, a.second->pType->ToString(0, tmpBuffer), m_analyzedTree);
            tmpBuffer.clear();
            const auto sizeB = SRSLTypeInfo::Instance().GetTypeSize(m_pAllocator, b.second->pType->ToString(0, tmpBuffer), m_analyzedTree);
            return sizeA < sizeB;
        });

        /// sort by type size from less to more
        std::sort(m_sharedWorkgroup.begin(), m_sharedWorkgroup.end(), [this, &tmpBuffer](const auto& a, const auto& b) -> bool {
            tmpBuffer.clear();
            const auto sizeA = SRSLTypeInfo::Instance().GetTypeSize(m_pAllocator, a.second->pType->ToString(0, tmpBuffer), m_analyzedTree);
            tmpBuffer.clear();
            const auto sizeB = SRSLTypeInfo::Instance().GetTypeSize(m_pAllocator, b.second->pType->ToString(0, tmpBuffer), m_analyzedTree);
            return sizeA < sizeB;
        });

        /// ------------------------------------------------------------------

        for (auto&& [defaultUniform, type] : GetDefaultUniforms()) {
            auto&& usedStages = m_useStack->IsVariableUsedInEntryPointsExt(defaultUniform);
            if (!usedStages.empty()) {
                SRSLUniformBlock::Field field;

                field.name = defaultUniform;
                field.type = type;
                field.isPublic = false;

                auto&& uniformBlock = m_uniformBlocks["BLOCK"];
                uniformBlock.fields.emplace_back(field);
                uniformBlock.stages.insert(usedStages.begin(), usedStages.end());
            }
        }

        for (auto&& [defaultUniform, type] : SR_SRSL_DEFAULT_SHARED_UNIFORMS) {
            auto&& usedStages = m_useStack->IsVariableUsedInEntryPointsExt(defaultUniform);
            if (!usedStages.empty()) {
                SRSLUniformBlock::Field field;

                field.name = defaultUniform;
                field.type = type;
                field.isPublic = false;

                auto&& uniformBlock = m_uniformBlocks["SHARED"];
                uniformBlock.fields.emplace_back(field);
                uniformBlock.stages.insert(usedStages.begin(), usedStages.end());
            }
        }

        for (auto&& [defaultPushConstant, type] : SR_SRSL_DEFAULT_PUSH_CONSTANTS) {
            auto&& usedStages = m_useStack->IsVariableUsedInEntryPointsExt(defaultPushConstant);
            if (!usedStages.empty()) {
                SRSLUniformBlock::Field field;

                field.name = defaultPushConstant;
                field.type = type;
                field.isPublic = false;

                m_pushConstants.fields.emplace_back(field);
                m_pushConstants.stages.insert(usedStages.begin(), usedStages.end());
            }
        }

        /// ------------------------------------------------------------------

        for (auto&& [name, block] : m_uniformBlocks) {
            block.Align(m_analyzedTree);
        }

        /// for (auto&& [name, block] : m_ssboBlocks) {
        ///     block.Align(m_analyzedTree);
        /// }

        m_pushConstants.Align(m_analyzedTree);

        /// ------------------------------------------------------------------

        return true;
    }

    bool SRSLShader::PrepareSamplers() {
        SR_TRACY_ZONE;

        for (auto&& pUnit : m_analyzedTree->pLexicalTree->lexicalTree) {
            auto&& pVariable = dynamic_cast<SRSLVariable*>(pUnit);
            if (!pVariable || !pVariable->pDecorators) {
                continue;
            }

            if (!SR_SRSL_NS::IsSampler(pVariable->GetType())) {
                continue;
            }

            auto&& stages = m_useStack->IsVariableUsedInEntryPointsExt(pVariable->GetName());
            if (stages.empty()) {
                continue;
            }

            if (auto&& pDecorator = pVariable->pDecorators->Find("uniform")) {
                SRSLSampler sampler;

                sampler.type = pVariable->GetType();
                sampler.isPublic = bool(pVariable->pDecorators->Find("public"));
                sampler.isUnfilterable = bool(pVariable->pDecorators->Find("unfilterable"));
                sampler.stages = std::move(stages);

                if (pVariable->pExpr) {
                    if (pVariable->pExpr->isString) {
                        sampler.defaultValue = SR_UTILS_NS::StringAtom(pVariable->pExpr->token);
                    }
                    else {
                        SR_WARN("SRSLShader::PrepareSamplers() : invalid default value!");
                    }
                }

                if (auto&& pAttachment = pVariable->pDecorators->Find("attachment"); pAttachment && pAttachment->args.size() == 1) {
                    sampler.attachment = SR_UTILS_NS::LexicalCast<int32_t>(pAttachment->args.front()->token);
                }

                m_samplers[pVariable->GetName()] = sampler;
            }
        }

        for (auto&& [defaultSampler, type] : SR_SRSL_DEFAULT_SAMPLERS) {
            auto&& stages = m_useStack->IsVariableUsedInEntryPointsExt(defaultSampler);
            if (stages.empty()) {
                continue;
            }

            SRSLSampler sampler;

            sampler.type = type;
            sampler.isPublic = false;
            sampler.stages = stages;

            m_samplers[defaultSampler] = sampler;
        }

        return true;
    }

    bool SRSLShader::Export(ShaderLanguage shaderLanguage) const {
        SR_TRACY_ZONE;

        auto&& [result, stages] = GenerateStages(shaderLanguage);

        if (result.HasErrors()) {
            SR_ERROR("SRSLShader::Export() : " + result.ToString(m_includes));
            return false;
        }

        for (auto&& [stage, code] : stages) {
            if (m_createInfo.stages.count(stage) == 0) {
                SRHalt("Unknown stage!");
                return false;
            }

            auto&& path = SR_UTILS_NS::ResourceManager::Instance().GetCachePath().Concat("Shaders").Concat(m_createInfo.stages.at(stage).path);
            if (!SR_UTILS_NS::FileSystem::WriteToFile(path, code)) {
                SR_ERROR("SRSLShader::Export() : failed to write file!\n\tPath: " + path.ToString());
                return false;
            }
        }

        return true;
    }

    bool SRSLShader::PrepareStages() {
        SR_TRACY_ZONE;

        /// расставляем биндинги всем данным в шейдере
        {
            uint64_t binding = 0;

            for (auto&& [name, block] : m_uniformBlocks) {
                block.binding = binding;
                ++binding;
            }

            for (auto&& [name, block] : m_ssboBlocks) {
                block.binding = binding;
                ++binding;
            }

            for (auto&& [samplerName, sampler] : m_samplers) {
                sampler.binding = binding;
                ++binding;
            }
        }

        for (auto&& [stage, entryPoint] : SR_SRSL_ENTRY_POINTS) {
            auto&& pFunction = m_analyzedTree->pLexicalTree->FindFunction(entryPoint);
            if (!pFunction) {
                continue;
            }

            if (stage == ShaderStage::Compute) {
                if (auto&& pComputeDecorator = pFunction->pDecorators->Find("THREADS")) {
                    if (pComputeDecorator->args.size() != 3) {
                        SR_ERROR("SRSLShader::PrepareStages() : compute shader must have 3 args! Shader: {}", m_path);
                        return false;
                    }

                    m_computeWorkGroupSize = SR_MATH_NS::UVector3(
                        SR_UTILS_NS::LexicalCast<uint32_t>(pComputeDecorator->args[0]->token),
                        SR_UTILS_NS::LexicalCast<uint32_t>(pComputeDecorator->args[1]->token),
                        SR_UTILS_NS::LexicalCast<uint32_t>(pComputeDecorator->args[2]->token)
                    );

                    if (m_computeWorkGroupSize.HasZero()) {
                        SR_ERROR("SRSLShader::PrepareStages() : compute shader work group size must not be zero! Shader: {}", m_path);
                        return false;
                    }
                }
                else {
                    SR_ERROR("SRSLShader::PrepareStages() : compute shader must have 'THREADS' decorator!");
                    return false;
                }
            }

            m_createInfo.stages[stage].path = "{}/{}/shader.{}"_format(m_path.RemoveSubPath(CoreResLoader::GetResPath()), m_params.GetHash(), SR_SRSL_STAGE_EXTENSIONS.at(stage));
            //SRAssert(!m_createInfo.stages[stage].path.ToStringView().starts_with("Resources"));

            /// блоки юниформ

            for (auto&& [name, block] : m_uniformBlocks) {
                if (block.stages.count(stage) == 0) {
                    continue;
                }

                Uniform uniform = { };
                uniform.binding = block.binding;
                uniform.size = block.size;
                uniform.stage = stage;
                uniform.type = LayoutBinding::Uniform;

                m_createInfo.uniforms.emplace_back(uniform);
            }

            for (auto&& [name, block] : m_ssboBlocks) {
                if (block.stages.count(stage) == 0) {
                    continue;
                }

                Uniform uniform = { };
                uniform.binding = block.binding;
                uniform.size = block.size;
                uniform.stage = stage;
                uniform.type = LayoutBinding::SSBO;
                uniform.storageReadOnly = block.isReadOnly.has_value() && block.isReadOnly.value();

                m_createInfo.uniforms.emplace_back(uniform);
            }

            /// текстуры/аттачменты

            for (auto&& [name, sampler] : m_samplers) {
                if (sampler.stages.count(stage) == 0) {
                    continue;
                }

                Uniform uniform = { };
                uniform.binding = sampler.binding;
                uniform.size = 0;
                uniform.stage = stage;
                uniform.samplerDimension = SamplerDimensionFromTypeName(sampler.type.ToStringView());

                if (sampler.attachment >= 0) {
                    uniform.type = LayoutBinding::Attachhment;
                }
                else if (sampler.isUnfilterable) {
                    uniform.type = LayoutBinding::UnfilterableSampler2D;
                }
                else {
                    uniform.type = LayoutBinding::Sampler2D;
                }

                m_createInfo.uniforms.emplace_back(uniform);
            }

            /// push-constant'ы

            if (m_pushConstants.stages.count(stage) == 1) {
                SRShaderPushConstant pushConstant;
                pushConstant.offset = 0;
                /// Выравнивание по 16 байт. Работает для Vulkan, для остальных неизвестно. Может отличаться в зависимости от устройства
                pushConstant.size = SR_MAX(16, m_pushConstants.size);
                m_createInfo.stages[stage].pushConstants.emplace_back(pushConstant);
            }
        }

        return true;
    }

    float_t SRSLShader::EvalExpressionFloat(SRSLExpr* pExpression) const {
        if (!pExpression->args.empty()) {
            SR_ERROR("SRSLShader::EvalExpressionFloat() : invalid expression args count! Count: " + std::to_string(pExpression->args.size()));
            return 0.0f;
        }
        return SR_UTILS_NS::LexicalCast<float_t>(pExpression->token);
    }

    int32_t SRSLShader::EvalExpressionInt(SRSLExpr *pExpression) const {
        if (!pExpression->args.empty()) {
            SR_ERROR("SRSLShader::EvalExpressionInt() : invalid expression args count! Count: " + std::to_string(pExpression->args.size()));
            return 0;
        }
        return SR_UTILS_NS::LexicalCast<int32_t>(pExpression->token);
    }

    SR_MATH_NS::FVector2 SRSLShader::EvalExpressionVec2(SRSLExpr* pExpression) const {
        if (pExpression->args.size() == 2) {
            const float_t x = EvalExpressionFloat(pExpression->args[0]);
            const float_t y = EvalExpressionFloat(pExpression->args[1]);
            return SR_MATH_NS::FVector2(x, y);
        }

        if (pExpression->args.size() == 1) {
            const float_t x = EvalExpressionFloat(pExpression->args[0]);
            return SR_MATH_NS::FVector2(x, x);
        }

        SR_ERROR("SRSLShader::EvalExpressionVec2() : invalid expression args count! Count: " + std::to_string(pExpression->args.size()));
        return SR_MATH_NS::FVector2::Zero();
    }

    SR_MATH_NS::FVector3 SRSLShader::EvalExpressionVec3(SRSLExpr* pExpression) const {
        if (pExpression->args.size() == 3) {
            const float_t x = EvalExpressionFloat(pExpression->args[0]);
            const float_t y = EvalExpressionFloat(pExpression->args[1]);
            const float_t z = EvalExpressionFloat(pExpression->args[2]);
            return SR_MATH_NS::FVector3(x, y, z);
        }

        if (pExpression->args.size() == 1) {
            const float_t x = EvalExpressionFloat(pExpression->args[0]);
            return SR_MATH_NS::FVector3(x, x, x);
        }

        SR_ERROR("SRSLShader::EvalExpressionVec3() : invalid expression args count! Count: " + std::to_string(pExpression->args.size()));
        return SR_MATH_NS::FVector3::Zero();
    }

    SR_MATH_NS::IVector3 SRSLShader::EvalExpressionIVec3(SRSLExpr* pExpression) const {
        if (pExpression->args.size() == 3) {
            const int32_t x = EvalExpressionInt(pExpression->args[0]);
            const int32_t y = EvalExpressionInt(pExpression->args[1]);
            const int32_t z = EvalExpressionInt(pExpression->args[2]);
            return SR_MATH_NS::IVector3(x, y, z);
        }

        if (pExpression->args.size() == 1) {
            const int32_t x = EvalExpressionInt(pExpression->args[0]);
            return SR_MATH_NS::IVector3(x, x, x);
        }

        SR_ERROR("SRSLShader::EvalExpressionIVec3() : invalid expression args count! Count: " + std::to_string(pExpression->args.size()));
        return SR_MATH_NS::IVector3::Zero();
    }

    SR_MATH_NS::FVector4 SRSLShader::EvalExpressionVec4(SRSLExpr* pExpression) const {
        if (pExpression->args.size() == 4) {
            const float_t x = EvalExpressionFloat(pExpression->args[0]);
            const float_t y = EvalExpressionFloat(pExpression->args[1]);
            const float_t z = EvalExpressionFloat(pExpression->args[2]);
            const float_t w = EvalExpressionFloat(pExpression->args[3]);
            return SR_MATH_NS::FVector4(x, y, z, w);
        }

        if (pExpression->args.size() == 1) {
            const float_t x = EvalExpressionFloat(pExpression->args[0]);
            return SR_MATH_NS::FVector4(x, x, x, x);
        }

        SR_ERROR("SRSLShader::EvalExpressionVec4() : invalid expression args count! Count: " + std::to_string(pExpression->args.size()));
        return SR_MATH_NS::FVector4();
    }

    std::optional<ShaderPropertyData> SRSLShader::EvalExpressionValue(SRSLExpr* pExpression, SRSLExpr* pType) const {
        if (!pExpression) {
            return std::nullopt;
        }

        if (pExpression->token == "vec2") {
            return EvalExpressionVec2(pExpression);
        }

        if (pExpression->token == "vec3") {
            return EvalExpressionVec3(pExpression);
        }

        if (pExpression->token == "ivec3") {
            return EvalExpressionIVec3(pExpression);
        }

        if (pExpression->token == "vec4") {
            return EvalExpressionVec4(pExpression);
        }

        if (pType->token == "int") {
            return EvalExpressionInt(pExpression);
        }

        if (pType->token == "float") {
            return EvalExpressionFloat(pExpression);
        }

        SRHalt("SRSLShader::EvalExpressionValue() : unknown expression token! Type: " + pExpression->token);

        return std::nullopt;
    }

    ISRSLCodeGenerator::SRSLCodeGenRes SRSLShader::GenerateStages(ShaderLanguage shaderLanguage) const {
        SR_TRACY_ZONE;
        ISRSLCodeGenerator::SRSLCodeGenRes codeGenRes;

        switch (shaderLanguage) {
            case ShaderLanguage::PseudoCode:
                codeGenRes = SRSLPseudoCodeGenerator::Instance().GenerateStages(m_pAllocator, this);
                break;
            case ShaderLanguage::GLSL:
                codeGenRes = GLSLCodeGenerator::Instance().GenerateStages(m_pAllocator, this);
                break;
            case ShaderLanguage::WGSL:
                codeGenRes = WGSLCodeGenerator::Instance().GenerateStages(m_pAllocator, this);
                break;
            case ShaderLanguage::HLSL:
            case ShaderLanguage::Metal:
            default:
                SR_ERROR("SRSLShader::ToStringAtom() : unknown shader language! Language: {}", SR_UTILS_NS::EnumReflector::ToStringAtom(shaderLanguage));
                codeGenRes.first = SR_UTILS_NS::LexerDetails::LexerReturnCode::UnknownShaderLanguage;
                return codeGenRes;
        }

        return codeGenRes;
    }

    const SRSLUniformBlock::Field* SRSLShader::FindField(const SR_UTILS_NS::StringAtom& name) const {
        for (auto&& [blockName, block] : m_uniformBlocks) {
            for (auto&& field : block.fields) {
                if (field.name == name) {
                    return &field;
                }
            }
        }

        SR_WARN("SRSLShader::FindField() : field \"{}\" not found!", name);

        return nullptr;
    }

    const SRSLUniformBlock *SRSLShader::FindUniformBlock(const SR_UTILS_NS::StringAtom& name) const {
        for (auto&& [blockName, block] : m_uniformBlocks) {
            if (name == blockName) {
                return &block;
            }
        }

        return nullptr;
    }

    void SRSLShader::ClearShadersCache() {
        auto&& cachedPath = SR_UTILS_NS::ResourceManager::Instance().GetCachePath().Concat("Shaders");
        if (cachedPath.IsDir()) {
            SR_UTILS_NS::VFS::Instance().Delete(cachedPath);
            SR_LOG("SRSLShader::ClearShadersCache() : cache was cleared.");
        }
        else {
            SR_LOG("SRSLShader::ClearShadersCache() : cache is already clean!");
        }
    }

    const SRSLStructureStatement* SRSLShader::FindStructure(const SR_UTILS_NS::StringAtom& name) const {
        for (auto&& pUnit : m_analyzedTree->pLexicalTree->lexicalTree) {
            if (auto&& pStructure = dynamic_cast<SRSLStructureStatement*>(pUnit)) {
                if (pStructure->pName->token == name.ToStringView()) {
                    return pStructure;
                }
            }
        }
        return nullptr;
    }

    bool SRSLShader::IsMacroDefined(const SR_UTILS_NS::StringAtom& name) const {
        return m_params.IsDefined(name);
    }
}
