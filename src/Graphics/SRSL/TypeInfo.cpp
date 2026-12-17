//
// Created by Monika on 06.02.2023.
//

#include <Graphics/SRSL/TypeInfo.h>
#include <Graphics/SRSL/LexicalAnalyzer.h>
#include <Graphics/SRSL/MathExpression.h>
#include <Graphics/SRSL/Evaluator.h>
#include <Graphics/SRSL/ShaderVariables.h>

#include <Utils/Lexer/Lexer.h>

namespace SR_SRSL_NS {
    SR_UTILS_NS::Vector<uint64_t> SRSLTypeInfo::GetDimension(SR_UTILS_NS::IAllocator* pAllocator, SR_UTILS_NS::StringView code, const SRSLAnalyzedTree* pAnalyzedTree) {
        auto&& pTree = Analyze(pAllocator, code);
        if (!pTree) {
            return { };
        }

        return GetDimension(pTree->pLexicalTree->AsExpression(), pAnalyzedTree);
    }

    SR_UTILS_NS::Vector<uint64_t> SRSLTypeInfo::GetDimension(const SRSLExpr* pExpr, const SRSLAnalyzedTree* pAnalyzedTree) {
        SR_UTILS_NS::Vector<uint64_t> dimension;

        if (pExpr->isArray) {
            if (pExpr->args.size() == 2) {
                dimension.emplace_back(static_cast<uint64_t>(SRSLEvaluator::Instance().Evaluate(pExpr->args[1], pAnalyzedTree)));
            }
            else {
                dimension.emplace_back(0);
            }

            if (pExpr->args[0]->isArray) {
                auto&& subDimension = GetDimension(pExpr->args[0], pAnalyzedTree);
                dimension.insert(dimension.begin(), subDimension.begin(), subDimension.end());
            }
        }

        return dimension;
    }

    uint64_t SRSLTypeInfo::GetTypeSize(SR_UTILS_NS::IAllocator* pAllocator, SR_UTILS_NS::StringView code, const SRSLAnalyzedTree* pAnalyzedTree) {
        auto&& pTree = Analyze(pAllocator, code);
        if (!pTree) {
            return 0;
        }

        return GetTypeSize(pTree->pLexicalTree->AsExpression(), pAnalyzedTree);
    }

    uint64_t SRSLTypeInfo::GetAlignedTypeSize(SR_UTILS_NS::IAllocator* pAllocator, SR_UTILS_NS::StringView code, const SRSLAnalyzedTree* pAnalyzedTree) {
        auto&& pTree = Analyze(pAllocator, code);
        if (!pTree) {
            return 0;
        }

        return GetAlignedTypeSize(pTree->pLexicalTree->AsExpression(), pAnalyzedTree);
    }

    uint64_t SRSLTypeInfo::GetTypeSize(const SRSLExpr *pExpr, const SRSLAnalyzedTree* pAnalyzedTree) {
        if (pExpr->isCall) {
            SRHalt0();
            return 0;
        }

        uint64_t multiplier = 1;

        if (pExpr->isArray) {
            if (pExpr->args.size() == 2) {
                multiplier = static_cast<uint64_t>(SRSLEvaluator::Instance().Evaluate(pExpr->args[1], pAnalyzedTree));
            }
            else {
                return 0;
            }
        }

        const SR_UTILS_NS::String type = GetTypeName(pExpr);
        uint64_t typeSize = 1;

        if (SR_SRSL_TYPE_SIZE_TABLE.count(type.ToStringView()) == 1) {
            typeSize = SR_SRSL_TYPE_SIZE_TABLE.at(type.ToStringView());
        }
        else {
            typeSize = GetStructSize(type.ToStringView(), pAnalyzedTree);
        }

        if (multiplier > 1024 * 1024 * 16) {
            SRHalt("Something went wrong...");
            return 0;
        }

        return typeSize * multiplier;
    }

    uint64_t SRSLTypeInfo::GetAlignedTypeSize(const SRSLExpr *pExpr, const SRSLAnalyzedTree* pAnalyzedTree) {
        if (pExpr->isCall) {
            SRHalt0();
            return 0;
        }

        uint64_t multiplier = 1;

        if (pExpr->isArray) {
            if (pExpr->args.size() == 2) {
                multiplier = static_cast<uint64_t>(SRSLEvaluator::Instance().Evaluate(pExpr->args[1], pAnalyzedTree));
            }
            else {
                return 0;
            }
        }

        const SR_UTILS_NS::String type = GetTypeName(pExpr);
        uint64_t typeSize = 1;

        if (SR_SRSL_TYPE_SIZE_TABLE.count(type.ToStringView()) == 1) {
            typeSize = SR_SRSL_TYPE_SIZE_TABLE.at(type.ToStringView());
        }
        else {
            typeSize = GetStructSize(type.ToStringView(), pAnalyzedTree);
        }

        if (multiplier > 1024 * 1024 * 16 || typeSize == 0) {
            SRHalt("Something went wrong...");
            return 0;
        }

        const bool powerOfTwo = (typeSize & (typeSize - 1)) == 0;
        auto&& n = static_cast<uint64_t>(std::log2(typeSize));

        if (!powerOfTwo && multiplier > 1) {
            typeSize = std::pow(2, n + 1);
        }

        return typeSize * multiplier;
    }

    uint64_t SRSLTypeInfo::GetStructSize(SR_UTILS_NS::StringView name, const SRSLAnalyzedTree* pAnalyzedTree) {
        if (!pAnalyzedTree || !pAnalyzedTree->pLexicalTree) {
            return 0;
        }

        for (auto&& pUnit : pAnalyzedTree->pLexicalTree->lexicalTree) {
            auto&& pStructure = dynamic_cast<const SRSLStructureStatement*>(pUnit);
            if (!pStructure || !pStructure->pName || pStructure->pName->token != name || !pStructure->pLexicalTree) {
                continue;
            }

            uint64_t size = 0;
            for (auto&& pFieldUnit : pStructure->pLexicalTree->lexicalTree) {
                auto&& pField = dynamic_cast<const SRSLVariable*>(pFieldUnit);
                if (pField && pField->pType) {
                    size += GetTypeSize(pField->pType, pAnalyzedTree);
                }
            }
            return size;
        }

        SR_ERROR("SRSLTypeInfo::GetStructSize() : unknown type \"{}\"!", name);
        return 0;
    }

    SRSLAnalyzedTree* SRSLTypeInfo::Analyze(SR_UTILS_NS::IAllocator* pAllocator, SR_UTILS_NS::StringView code) {
        SR_TRACY_ZONE;
        auto&& lexems = SR_UTILS_NS::Lexer::Instance().ParseString(pAllocator, 16, code, 0);
        auto&& [pTree, result] = SRSLLexicalAnalyzer::Instance().Analyze(pAllocator, lexems);

        if (result.HasErrors()) {
            SR_ERROR("SRSLTypeInfo::Analyze() : failed to parse expression!");
            return nullptr;
        }

        if (pTree->pLexicalTree->lexicalTree.empty()) {
            SR_ERROR("SRSLTypeInfo::Analyze() : expression not found!");
            return nullptr;
        }

        auto&& pUnit = pTree->pLexicalTree->lexicalTree.back();
        if (!pUnit || pUnit->GetLexicalUnitType() != LexicalUnitType::Expr) {
            SR_ERROR("SRSLTypeInfo::Analyze() : expression not found!");
            return nullptr;
        }
        return pTree;
    }

    SR_UTILS_NS::String SRSLTypeInfo::GetTypeName(SR_UTILS_NS::IAllocator* pAllocator, SR_UTILS_NS::StringView code) {
        SR_TRACY_ZONE;
        auto&& pTree = Analyze(pAllocator, code);
        if (!pTree) {
            return { };
        }

        return GetTypeName(pTree->pLexicalTree->AsExpression());
    }

    SR_UTILS_NS::String SRSLTypeInfo::GetTypeName(const SRSLExpr *pExpr) {
        if (pExpr->isArray) {
            return GetTypeName(pExpr->args[0]);
        }

        SRAssert(!pExpr->isCall);

        return pExpr->token.DetachAllocator();
    }

    ShaderVarType SRSLTypeInfo::StringToType(SR_UTILS_NS::StringView str) {
        if (SR_SRSL_TYPE_STRINGS.count(str) == 1) {
            return SR_SRSL_TYPE_STRINGS.at(str);
        }

        return ShaderVarType::Unknown;
    }
}