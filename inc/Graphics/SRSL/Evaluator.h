//
// Created by Monika on 06.02.2023.
//

#ifndef SR_ENGINE_SRSL_EVALUATOR_H
#define SR_ENGINE_SRSL_EVALUATOR_H

#include <Graphics/SRSL/LexicalTree.h>
#include <Graphics/SRSL/ShaderType.h>

namespace SR_SRSL_NS {
    class SRSLEvaluator : public SR_UTILS_NS::Singleton<SRSLEvaluator> {
        SR_REGISTER_SINGLETON(SRSLEvaluator)
    public:
        SR_NODISCARD double_t Evaluate(SR_UTILS_NS::IAllocator* pAllocator, SR_UTILS_NS::StringView code);
        SR_NODISCARD double_t Evaluate(const SRSLExpr* pExpr);
        /// @param pAnalyzedTree дерево шейдера для подстановки [[const]]-констант, может быть nullptr
        SR_NODISCARD double_t Evaluate(const SRSLExpr* pExpr, const SRSLAnalyzedTree* pAnalyzedTree);
        /// @return false, если выражение не может быть вычислено препроцессором
        SR_NODISCARD bool MacroEvaluate(const SRSLExpr* pExpr, ShaderParams& params, bool& result) const;

    private:
        SR_NODISCARD double_t ApplyOperator(SR_UTILS_NS::StringView op, double_t left, double_t right) const;
        SR_NODISCARD bool MacroEvaluateInternal(const SRSLExpr* pExpr, int64_t& value) const;
        SR_NODISCARD bool MacroEvaluateIdentifier(SR_UTILS_NS::StringView identifier, int64_t& value) const;
        SR_NODISCARD static bool ParseInteger(SR_UTILS_NS::StringView token, int64_t& value);

    private:
        mutable ShaderParams* m_params = nullptr;

    };
}

#endif //SR_ENGINE_SRSL_EVALUATOR_H
