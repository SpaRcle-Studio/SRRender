//
// Created by Monika on 30.01.2023.
//

#ifndef SR_ENGINE_PSEUDOCODEGENERATOR_H
#define SR_ENGINE_PSEUDOCODEGENERATOR_H

#include <Graphics/SRSL/ICodeGenerator.h>

namespace SR_SRSL_NS {
    class SRSLPseudoCodeGenerator : public ISRSLCodeGenerator, public SR_UTILS_NS::Singleton<SRSLPseudoCodeGenerator> {
        SR_REGISTER_SINGLETON(SRSLPseudoCodeGenerator)
    protected:
        SRSLPseudoCodeGenerator() = default;
        ~SRSLPseudoCodeGenerator() override = default;

    public:
        SR_NODISCARD SRSLCodeGenRes GenerateStages(SR_UTILS_NS::IAllocator* pAllocator, const SRSLShader* pShader) override;

    protected:
        SR_NODISCARD virtual SR_UTILS_NS::String GenerateLexicalTree(SRSLLexicalTree* pLexicalTree, int32_t deep) const;
        SR_NODISCARD virtual SR_UTILS_NS::String GenerateVariable(SRSLVariable* pVariable, int32_t deep) const;
        SR_NODISCARD virtual SR_UTILS_NS::String GenerateFunction(SRSLFunction* pFunction, int32_t deep) const;

        SR_NODISCARD virtual SR_UTILS_NS::String GenerateDecorators(SRSLDecorators* pDecorators, int32_t deep) const;

        SR_NODISCARD virtual SR_UTILS_NS::String GenerateType(SRSLExpr* pExpr, int32_t deep) const;
        SR_NODISCARD virtual SR_UTILS_NS::String GenerateName(SRSLExpr* pExpr, int32_t deep) const;

        SR_NODISCARD virtual SR_UTILS_NS::String GenerateExpression(SRSLExpr* pExpr, int32_t deep) const;

        SR_NODISCARD virtual SR_UTILS_NS::String GenerateTab(int32_t deep) const;

    };
}

#endif //SR_ENGINE_PSEUDOCODEGENERATOR_H
