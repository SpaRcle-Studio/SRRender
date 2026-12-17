//
// Created by Monika on 06.02.2023.
//

#include <Graphics/SRSL/Evaluator.h>
#include <Graphics/SRSL/LexicalAnalyzer.h>
#include <Graphics/SRSL/MathExpression.h>

#include <Utils/Common/LexicalCast.h>
#include <Utils/Lexer/Lexer.h>

namespace SR_SRSL_NS {
    double_t SRSLEvaluator::Evaluate(SR_UTILS_NS::IAllocator* pAllocator, SR_UTILS_NS::StringView code) {
        SR_TRACY_ZONE;
        SR_GLOBAL_LOCK;

        auto&& lexems = SR_UTILS_NS::Lexer::Instance().ParseString(pAllocator, 16, code, 0);
        auto&& [pTree, result] = SRSLLexicalAnalyzer::Instance().Analyze(pAllocator, lexems);

        if (result.HasErrors()) {
            SR_ERROR("SSRSLEvaluator::Evaluate() : failed to parse expression!");
            return 0;
        }

        if (pTree->pLexicalTree->lexicalTree.empty()) {
            SR_ERROR("SRSLEvaluator::Evaluate() : expression not found!");
            return 0;
        }

        auto&& pExpr = dynamic_cast<SRSLExpr*>(pTree->pLexicalTree->lexicalTree.back());
        if (!pExpr) {
            SR_ERROR("SRSLEvaluator::Evaluate() : expression not found!");
            return 0;
        }

        return Evaluate(pExpr);
    }

    double_t SRSLEvaluator::Evaluate(const SRSLExpr* pExpr) {
        SR_GLOBAL_LOCK
        return Evaluate(pExpr, nullptr);
    }

    double_t SRSLEvaluator::Evaluate(const SRSLExpr* pExpr, const SRSLAnalyzedTree* pAnalyzedTree) {
        if (!pExpr) {
            return 0.0;
        }

        if (pExpr->args.empty()) {
            if (SR_MATH_NS::IsNumber(pExpr->token)) {
                return SR_UTILS_NS::LexicalCast<double_t>(pExpr->token);
            }

            int64_t integer = 0;
            if (ParseInteger(pExpr->token, integer)) {
                return static_cast<double_t>(integer);
            }

            /// размер массива может задаваться [[const]]-константой
            if (pAnalyzedTree && pAnalyzedTree->pLexicalTree) {
                for (auto&& pUnit : pAnalyzedTree->pLexicalTree->lexicalTree) {
                    auto&& pVariable = dynamic_cast<const SRSLVariable*>(pUnit);
                    if (pVariable && pVariable->pDecorators && pVariable->pDecorators->Find("const") && pVariable->pName
                        && pVariable->pName->token == pExpr->token && pVariable->pExpr) {
                        return Evaluate(pVariable->pExpr, pAnalyzedTree);
                    }
                }
            }

            SR_ERROR("SRSLEvaluator::Evaluate() : \"{}\" is not a constant expression!", pExpr->token);
            return 0.0;
        }

        if (pExpr->args.size() == 1 && pExpr->token == "-") {
            return -Evaluate(pExpr->args[0], pAnalyzedTree);
        }

        if (pExpr->args.size() == 1 && pExpr->isCall) {
            return Evaluate(pExpr->args[0], pAnalyzedTree);
        }

        if (pExpr->args.size() == 2) {
            return ApplyOperator(pExpr->token, Evaluate(pExpr->args[0], pAnalyzedTree), Evaluate(pExpr->args[1], pAnalyzedTree));
        }

        SR_ERROR("SRSLEvaluator::Evaluate() : invalid constant expression \"{}\"!", pExpr->token);

        return 0.0;
    }

    double_t SRSLEvaluator::ApplyOperator(SR_UTILS_NS::StringView op, double_t left, double_t right) const {
        if (op == "+") {
            return left + right;
        }
        else if (op == "-") {
            return left - right;
        }
        else if (op == "*") {
            return left * right;
        }
        else if (op == "/") {
            return left / right;
        }

        SRHalt("Invalid operator!");

        return 0.f;
    }

    bool SRSLEvaluator::MacroEvaluateInternal(const SRSLExpr* pExpr, int64_t& value) const {
        if (!pExpr) {
            return false;
        }

        if (pExpr->isCall) {
            if (pExpr->token != "defined" || pExpr->args.size() != 1 || !pExpr->args[0]) {
                SR_ERROR("SRSLEvaluator::MacroEvaluateInternal() : unsupported call in macro expression: {}", pExpr->token);
                return false;
            }
            value = m_params->IsDefined(pExpr->args[0]->token) ? 1 : 0;
            return true;
        }

        if (pExpr->args.empty()) {
            return MacroEvaluateIdentifier(pExpr->token, value);
        }

        if (pExpr->args.size() == 1) {
            int64_t argument = 0;
            if (!MacroEvaluateInternal(pExpr->args[0], argument)) {
                return false;
            }

            if (pExpr->token == "!") {
                value = argument == 0 ? 1 : 0;
                return true;
            }
            if (pExpr->token == "-") {
                value = -argument;
                return true;
            }
            if (pExpr->token == "~") {
                value = ~argument;
                return true;
            }

            SR_ERROR("SRSLEvaluator::MacroEvaluateInternal() : unsupported unary operator in macro expression: {}", pExpr->token);
            return false;
        }

        if (pExpr->args.size() != 2) {
            SR_ERROR("SRSLEvaluator::MacroEvaluateInternal() : invalid macro expression: {}", pExpr->token);
            return false;
        }

        int64_t left = 0;
        if (!MacroEvaluateInternal(pExpr->args[0], left)) {
            return false;
        }

        auto&& op = pExpr->token;

        if (op == "&&" && left == 0) {
            value = 0;
            return true;
        }

        if (op == "||" && left != 0) {
            value = 1;
            return true;
        }

        int64_t right = 0;
        if (!MacroEvaluateInternal(pExpr->args[1], right)) {
            return false;
        }

        if ((op == "/" || op == "%") && right == 0) {
            SR_ERROR("SRSLEvaluator::MacroEvaluateInternal() : division by zero in macro expression!");
            return false;
        }

        if (op == "&&" || op == "||") {
            value = right != 0 ? 1 : 0;
        }
        else if (op == "==") {
            value = left == right ? 1 : 0;
        }
        else if (op == "!=") {
            value = left != right ? 1 : 0;
        }
        else if (op == "<") {
            value = left < right ? 1 : 0;
        }
        else if (op == ">") {
            value = left > right ? 1 : 0;
        }
        else if (op == "<=") {
            value = left <= right ? 1 : 0;
        }
        else if (op == ">=") {
            value = left >= right ? 1 : 0;
        }
        else if (op == "+") {
            value = left + right;
        }
        else if (op == "-") {
            value = left - right;
        }
        else if (op == "*") {
            value = left * right;
        }
        else if (op == "/") {
            value = left / right;
        }
        else if (op == "%") {
            value = left % right;
        }
        else if (op == "&") {
            value = left & right;
        }
        else if (op == "|") {
            value = left | right;
        }
        else if (op == "^") {
            value = left ^ right;
        }
        else if (op == "<<") {
            value = left << right;
        }
        else if (op == ">>") {
            value = left >> right;
        }
        else {
            SR_ERROR("SRSLEvaluator::MacroEvaluateInternal() : unsupported operator in macro expression: {}", op);
            return false;
        }

        return true;
    }

    bool SRSLEvaluator::MacroEvaluate(const SRSLExpr* pExpr, ShaderParams& params, bool& result) const {
        m_params = &params;
        int64_t value = 0;
        const bool isValid = MacroEvaluateInternal(pExpr, value);
        m_params = nullptr;
        result = value != 0;
        return isValid;
    }

    bool SRSLEvaluator::ParseInteger(SR_UTILS_NS::StringView token, int64_t& value) {
        if (token.empty()) {
            return false;
        }

        while (!token.empty() && (token.back() == 'u' || token.back() == 'U')) {
            token.remove_suffix(1);
        }

        const SR_UTILS_NS::String buffer(token);
        char* pEnd = nullptr;
        value = static_cast<int64_t>(strtoll(buffer.c_str(), &pEnd, 0));
        return pEnd && *pEnd == '\0' && pEnd != buffer.c_str();
    }

    bool SRSLEvaluator::MacroEvaluateIdentifier(SR_UTILS_NS::StringView identifier, int64_t& value) const {
        if (identifier == "true") {
            value = 1;
            return true;
        }

        if (identifier == "false") {
            value = 0;
            return true;
        }

        if (ParseInteger(identifier, value)) {
            return true;
        }

        if (!SR_UTILS_NS::LexerDetails::IsIdentifier(identifier)) {
            SR_ERROR("SRSLEvaluator::MacroEvaluateIdentifier() : invalid token in macro expression: {}", identifier);
            return false;
        }

        if (!m_params->IsDefined(identifier)) {
            value = 0;
            return true;
        }

        const SR_UTILS_NS::StringView macroValue = m_params->GetParam(identifier);
        if (macroValue.empty()) {
            value = 1;
            return true;
        }

        if (!ParseInteger(macroValue, value)) {
            SR_ERROR("SRSLEvaluator::MacroEvaluateIdentifier() : macro \"{}\" has non-integer value \"{}\"", identifier, macroValue);
            return false;
        }

        return true;
    }
}