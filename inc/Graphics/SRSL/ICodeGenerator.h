//
// Created by Monika on 30.01.2023.
//

#ifndef SR_ENGINE_ICODEGENERATOR_H
#define SR_ENGINE_ICODEGENERATOR_H

#include <Graphics/SRSL/LexicalTree.h>
#include <Graphics/Pipeline/ShaderUtils.h>

#include <Utils/Lexer/LexerUtils.h>

namespace SR_SRSL_NS {
    class SRSLShader;

    class SR_GRAPHICS_DLL_API ISRSLCodeGenerator {
    public:
        using SRSLCodeGenRes = SR_UTILS_NS::Pair<SR_UTILS_NS::LexerDetails::LexerResult, SR_UTILS_NS::Map<ShaderStage, SR_UTILS_NS::String>>;

    protected:
        ISRSLCodeGenerator() = default;
        virtual ~ISRSLCodeGenerator() = default;

    protected:
        SR_NODISCARD virtual SRSLCodeGenRes GenerateStages(SR_UTILS_NS::IAllocator* pAllocator, const SRSLShader* pShader) = 0;
        SR_NODISCARD SR_UTILS_NS::StringView GenerateTab(int32_t deep) const;

    protected:
        void Clear();

    protected:
        SR_UTILS_NS::LexerDetails::LexerResult m_result;
        mutable SR_UTILS_NS::String m_tabs;

    };
}

#endif //SR_ENGINE_ICODEGENERATOR_H
