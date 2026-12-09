//
// Created by Monika on 12.11.2026.
//

#include <Graphics/SRSL/CodeGen/WGSLGenerator.h>
#include <Graphics/SRSL/Shader.h>
#include <Graphics/SRSL/ShaderVariables.h>
#include <Graphics/SRSL/CodeGen/WGSLDetail.h>

namespace SR_SRSL_NS {
    SR_UTILS_NS::StringView WGSLGenerator::GetSharedVariableType(const SRSLShader* pShader, const SRSLVariable* pVariable) const {
        SR_TRACY_ZONE;
        if (!pVariable || !pVariable->pType) {
            return { };
        }
        m_tmpBuffer.clear();
        const auto rawType = pVariable->pType->ToString(0, m_tmpBuffer);
        const auto& strippedType = DescribeType(rawType, pShader->GetAnalyzedTree()).base;
        return WGSLDetail::GenerateType(strippedType.empty() ? KeepText(rawType) : strippedType.ToStringView());
    }

    SR_UTILS_NS::StringView WGSLGenerator::GetResourceType(SR_UTILS_NS::StringView type) const {
        SR_TRACY_ZONE;
        const auto& description = DescribeType(type, m_pCurrentShader->GetAnalyzedTree());
        const auto baseType = WGSLDetail::GenerateType(description.base);
        if (description.dimensions.empty()) { return baseType; }
        const auto found = m_arrayTypes.find(&description);
        if (found != m_arrayTypes.end()) { return found->second; }
        return m_arrayTypes.emplace(&description, WGSLDetail::ToWGSLArrayType(baseType, description.dimensions)).first->second;
    }

    void WGSLGenerator::RegisterVariableType(SR_UTILS_NS::StringView name, SR_UTILS_NS::StringView wgslType) const {
        SR_TRACY_ZONE;
        if (name.empty() || wgslType.empty()) {
            return;
        }
        auto it = m_variableTypes.find(name);
        if (m_scopeDepth > 0) {
            m_typeBindings.emplace_back(TypeBinding {
                SR_UTILS_NS::String(name, &m_scratch),
                it != m_variableTypes.end() ? std::move(it->second) : SR_UTILS_NS::String(&m_scratch),
                it != m_variableTypes.end()
            });
        }
        if (it != m_variableTypes.end()) {
            it->second = SR_UTILS_NS::String(wgslType, &m_scratch);
        }
        else {
            m_variableTypes.emplace(KeepText(name), SR_UTILS_NS::String(wgslType, &m_scratch));
        }
    }

    void WGSLGenerator::CollectDeclaredTypes(const SRSLShader* pShader) const {
        SR_TRACY_ZONE;
        auto&& registerField = [this](const auto& field) {
            RegisterVariableType(field.name.ToStringView(), GetResourceType(field.type));
        };

        for (auto&& [blockName, uniformBlock] : pShader->GetUniformBlocks()) {
            for (auto&& field : uniformBlock.fields) {
                registerField(field);
            }
        }

        for (auto&& [blockName, ssboBlock] : pShader->GetSSBOBlocks()) {
            for (auto&& field : ssboBlock.fields) {
                registerField(field);
            }
        }

        for (auto&& field : pShader->GetPushConstants().fields) {
            registerField(field);
        }

        for (auto&& [name, pVariable] : pShader->GetShared()) {
            RegisterVariableType(name.ToStringView(), GetSharedVariableType(pShader, pVariable));
        }

        for (auto&& [name, pVariable] : pShader->GetSharedWorkgroup()) {
            RegisterVariableType(name.ToStringView(), GetSharedVariableType(pShader, pVariable));
        }

        for (auto&& pConstant : CollectUsedConstants(pShader)) {
            auto&& pName = pConstant->pName->isArray && !pConstant->pName->args.empty() ? pConstant->pName->args[0] : pConstant->pName;
            RegisterVariableType(KeepText(pName->GetAsName()), KeepText(GetVariableType(pConstant)));
        }

        for (auto&& [name, sampler] : pShader->GetSamplers()) {
            if (sampler.type.ToStringView() == "sampler2DArray") {
                RegisterVariableType(name.ToStringView(), "texture_2d_array<f32>");
            }
            else if (sampler.type.ToStringView() == "sampler2DArrayDepth") {
                RegisterVariableType(name.ToStringView(), "texture_depth_2d_array");
            }
        }

        pShader->GetCreateInfo().vertexLayoutDescriptions.ForEachAttribute(
            [this](const SR_UTILS_NS::VertexAttributeDescription& vertexAttribute, uint32_t) {
                RegisterVariableType(
                    SR_UTILS_NS::VertexAttributeToName(vertexAttribute.attribute),
                    WGSLDetail::VertexAttributeFormatToString(vertexAttribute.format, vertexAttribute.count)
                );
            });

        RegisterVariableType("OUT_POSITION", "vec4<f32>");
        RegisterVariableType("COLOR", "vec4<f32>");
        RegisterVariableType("FRAG_COORD", "vec4<f32>");

        if (pShader->GetAnalyzedTree() && pShader->GetAnalyzedTree()->pLexicalTree) {
            for (auto&& pUnit : pShader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
                auto&& pFunction = dynamic_cast<SRSLFunction*>(pUnit);
                if (!pFunction || !pFunction->pName || !pFunction->pType) {
                    continue;
                }
                m_tmpBuffer.clear();
                const SR_UTILS_NS::StringView returnType = WGSLDetail::GenerateType(pFunction->pType->ToString(0, m_tmpBuffer));
                if (!returnType.empty() && returnType != "void") {
                    m_functionReturnTypes[pFunction->pName->token.ToStringView()] = SR_UTILS_NS::String(returnType, &m_scratch);
                }
            }
        }
    }

    SR_UTILS_NS::StringView WGSLGenerator::InferLiteralType(SR_UTILS_NS::StringView token) {
        if (token == "true" || token == "false") {
            return "bool";
        }

        if (!WGSLDetail::IsNumericLiteral(token)) {
            return { };
        }

        const bool isHex = token.size() > 1 && (token[1] == 'x' || token[1] == 'X');
        if (!isHex && (token.find(".") != SR_UTILS_NS::StringView::npos || token.find("e") != SR_UTILS_NS::StringView::npos || token.find("E") != SR_UTILS_NS::StringView::npos)) {
            return "f32";
        }

        if (token.back() == 'u' || token.back() == 'U') {
            return "u32";
        }

        return "i32";
    }

    SR_UTILS_NS::StringView WGSLGenerator::InferStructFieldType(SR_UTILS_NS::StringView structType, SR_UTILS_NS::StringView field) const {
        if (!m_pCurrentShader) {
            return { };
        }

        auto&& pStructure = m_pCurrentShader->FindStructure(structType);
        if (!pStructure || !pStructure->pLexicalTree) {
            return { };
        }

        for (auto&& pUnit : pStructure->pLexicalTree->lexicalTree) {
            auto&& pVariable = dynamic_cast<const SRSLVariable*>(pUnit);
            if (!pVariable || !pVariable->pName || !pVariable->pType || pVariable->pName->GetAsName() != field) {
                continue;
            }

            m_tmpBuffer.clear();
            return GetResourceType(KeepText(pVariable->pType->ToString(0, m_tmpBuffer)));
        }

        return { };
    }

    SR_UTILS_NS::StringView WGSLGenerator::InferExprType(const SRSLExpr* pExpr) const {
        SR_TRACY_ZONE;
        if (!pExpr) {
            return { };
        }

        const SR_UTILS_NS::String& token = pExpr->token;

        if (pExpr->isCall) {
            /// конструктор типа: GenerateType() меняет имя только для известных типов
            const SR_UTILS_NS::StringView asType = WGSLDetail::GenerateType(token);
            if (asType != token && !asType.empty()) {
                return asType;
            }

            /// функции, не меняющие тип аргумента
            static const SR_HTYPES_NS::FlatHashSet<SR_UTILS_NS::StringView> passThrough = {
                "transpose", "inverse", "normalize", "abs", "min", "max", "clamp", "mix",
                "floor", "ceil", "round", "fract", "sign", "saturate", "pow", "sqrt", "exp", "log",
                "exp2", "log2", "sin", "cos", "tan", "asin", "acos", "atan", "radians", "degrees",
                "trunc", "inversesqrt", "reflect", "refract", "faceforward", "dFdx", "dFdy", "fwidth", "mod"
            };
            if (passThrough.count(token) > 0 && !pExpr->args.empty()) {
                return InferExprType(pExpr->args[0]);
            }

            if ((token == "length" || token == "distance" || token == "dot" || token == "determinant") && !pExpr->args.empty()) {
                const char kind = WGSLDetail::ScalarKind(InferExprType(pExpr->args[0]));
                return WGSLDetail::MakeNumericType(kind == 0 ? 'f' : kind, 1);
            }

            if (token.ToStringView().starts_with("atomic") && !pExpr->args.empty()) {
                return InferExprType(pExpr->args[0]);
            }

            if (token == "texture" || token == "textureLod" || token == "texelFetch" || token == "textureGrad") {
                return "vec4<f32>";
            }

            if (token == "any" || token == "all") {
                return "bool";
            }

            if ((token == "lessThan" || token == "lessThanEqual" || token == "greaterThan" || token == "greaterThanEqual"
                || token == "equal" || token == "notEqual" || token == "not") && !pExpr->args.empty()) {
                return WGSLDetail::MakeNumericType('b', WGSLDetail::VectorSize(InferExprType(pExpr->args[0])));
            }

            if (token == "step" && pExpr->args.size() == 2) {
                return InferExprType(pExpr->args[1]);
            }

            if (token == "smoothstep" && pExpr->args.size() == 3) {
                return InferExprType(pExpr->args[2]);
            }

            if (token == "cross") {
                return "vec3<f32>";
            }

            if (token == "textureSize" && !pExpr->args.empty()) {
                const SR_UTILS_NS::StringView textureType = InferExprType(pExpr->args[0]);
                const bool isVolume = textureType.find("3d") != SR_UTILS_NS::StringView::npos || textureType.find("array") != SR_UTILS_NS::StringView::npos;
                return isVolume ? "vec3<i32>" : "vec2<i32>";
            }

            if ((token == "floatBitsToInt" || token == "floatBitsToUint" || token == "intBitsToFloat" || token == "uintBitsToFloat") && !pExpr->args.empty()) {
                const char kind = token == "floatBitsToInt" ? 'i' : (token == "floatBitsToUint" ? 'u' : 'f');
                return WGSLDetail::MakeNumericType(kind, WGSLDetail::VectorSize(InferExprType(pExpr->args[0])));
            }

            if (auto&& pFunction = ResolveFunction(pExpr); pFunction && pFunction->pType) {
                m_tmpBuffer.clear();
                const SR_UTILS_NS::StringView returnType = WGSLDetail::GenerateType(KeepText(pFunction->pType->ToString(0, m_tmpBuffer)));
                return returnType == "void" ? SR_UTILS_NS::StringView() : returnType;
            }

            auto&& it = m_functionReturnTypes.find(token);
            if (it != m_functionReturnTypes.end()) {
                return it->second;
            }

            return { };
        }

        if (pExpr->isArray && pExpr->args.size() == 2) {
            const SR_UTILS_NS::StringView baseType = InferExprType(pExpr->args[0]);
            /// индексация матрицы даёт её столбец
            if (WGSLDetail::MatrixColumns(baseType) > 0) {
                return WGSLDetail::MatrixColumnType(baseType);
            }
            if (WGSLDetail::VectorSize(baseType) > 1) {
                return WGSLDetail::MakeNumericType(WGSLDetail::ScalarKind(baseType), 1);
            }
            if (baseType.starts_with("array<")) {
                return WGSLDetail::ArrayElementType(baseType);
            }
            return { };
        }

        if (token == "." && pExpr->args.size() == 2 && pExpr->args[1]) {
            const SR_UTILS_NS::StringView baseType = InferExprType(pExpr->args[0]);
            const SR_UTILS_NS::StringView member = pExpr->args[1]->token;
            if (WGSLDetail::VectorSize(baseType) > 0 && WGSLDetail::IsSwizzle(member)) {
                return WGSLDetail::MakeNumericType(WGSLDetail::ScalarKind(baseType), static_cast<uint32_t>(member.size()));
            }
            return InferStructFieldType(baseType, member);
        }

        if (pExpr->args.empty()) {
            if (auto&& literalType = InferLiteralType(token); !literalType.empty()) {
                return literalType;
            }
            auto&& it = m_variableTypes.find(token);
            if (it != m_variableTypes.end()) {
                return it->second;
            }
            return { };
        }

        if (pExpr->args.size() == 1) {
            if (token == "!") {
                return "bool";
            }
            return InferExprType(pExpr->args[0]);
        }

        if (pExpr->args.size() == 2) {
            if (token == "==" || token == "!=" || token == "<" || token == ">" || token == "<=" || token == ">="
                || token == "&&" || token == "||" || token == "^^") {
                return "bool";
            }

            if (token == ":") {
                return InferExprType(pExpr->args[1]);
            }

            if (token == "=" || WGSLDetail::IsCompoundAssignment(token) || token == "<<" || token == ">>") {
                return InferExprType(pExpr->args[0]);
            }

            if (token == "+" || token == "-" || token == "*" || token == "/" || token == "%" || token == "&" || token == "|" || token == "^") {
                const SR_UTILS_NS::StringView left = InferExprType(pExpr->args[0]);
                const SR_UTILS_NS::StringView right = InferExprType(pExpr->args[1]);
                if (left == right) {
                    return left;
                }

                /// матрица * вектор даёт вектор
                if (token == "*") {
                    if (WGSLDetail::MatrixColumns(left) > 0 && WGSLDetail::VectorSize(right) > 1) {
                        return right;
                    }
                    if (WGSLDetail::MatrixColumns(right) > 0 && WGSLDetail::VectorSize(left) > 1) {
                        return left;
                    }
                    if (WGSLDetail::MatrixColumns(left) > 0) {
                        return left;
                    }
                    if (WGSLDetail::MatrixColumns(right) > 0) {
                        return right;
                    }
                }

                const char leftKind = WGSLDetail::ScalarKind(left);
                const char rightKind = WGSLDetail::ScalarKind(right);
                if (leftKind == 0 || rightKind == 0) {
                    return leftKind == 0 ? right : left;
                }

                const char kind = GetPromotedKind(leftKind, rightKind);
                return WGSLDetail::MakeNumericType(kind, SR_MAX(WGSLDetail::VectorSize(left), WGSLDetail::VectorSize(right)));
            }
        }

        return { };
    }

    char WGSLGenerator::GetPromotedKind(char left, char right) {
        if (left == 'f' || right == 'f') {
            return 'f';
        }
        if (left == 'u' || right == 'u') {
            return 'u';
        }
        return left;
    }
}
