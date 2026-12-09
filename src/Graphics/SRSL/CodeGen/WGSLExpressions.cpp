//
// Created by Monika on 12.11.2026.
//

#include <Graphics/SRSL/CodeGen/WGSLGenerator.h>
#include <Graphics/SRSL/Shader.h>
#include <Graphics/SRSL/ShaderVariables.h>
#include <Graphics/SRSL/CodeGen/WGSLDetail.h>

namespace SR_SRSL_NS {
    SR_UTILS_NS::String WGSLGenerator::GenerateExpression(const SRSLExpr* expression, int32_t deep) const {
        SR_TRACY_ZONE;
        if (!expression) {
            return {};
        }
        SR_UTILS_NS::String code;
        code.reserve(128);
        AppendExpression(code, expression, deep);
        return code;
    }

    bool WGSLGenerator::IsAbstractLiteral(const SRSLExpr* pExpr) {
        if (!pExpr) {
            return false;
        }

        if (pExpr->args.size() == 1 && !pExpr->isCall && (pExpr->token == "-" || pExpr->token == "+")) {
            return IsAbstractLiteral(pExpr->args[0]);
        }

        if (!pExpr->args.empty() || pExpr->isCall) {
            return false;
        }

        const SR_UTILS_NS::StringView type = InferLiteralType(pExpr->token);
        return type == "i32" || type == "f32";
    }

    bool WGSLGenerator::IsNegativeLiteral(const SRSLExpr* pExpr) {
        return pExpr && pExpr->args.size() == 1 && !pExpr->isCall && pExpr->token == "-" && IsAbstractLiteral(pExpr->args[0]);
    }

    void WGSLGenerator::CollectAtomicFields(const SRSLExpr* pExpr) const {
        if (!pExpr) {
            return;
        }

        if (pExpr->isCall && pExpr->token.ToStringView().starts_with("atomic") && !pExpr->args.empty()) {
            const SRSLExpr* pTarget = pExpr->args[0];
            while (pTarget && (pTarget->isArray || pTarget->token == ".") && !pTarget->args.empty()) {
                pTarget = pTarget->args[0];
            }
            if (pTarget && !pTarget->token.empty()) {
                m_atomicFields.insert(pTarget->token);
            }
        }

        for (auto&& pArg : pExpr->args) {
            CollectAtomicFields(pArg);
        }
    }

    void WGSLGenerator::CollectAtomicFields(const SRSLLexicalTree* pTree) const {
        if (!pTree) {
            return;
        }

        for (auto&& pUnit : pTree->lexicalTree) {
            if (auto&& pExpr = dynamic_cast<const SRSLExpr*>(pUnit)) {
                CollectAtomicFields(pExpr);
            }
            else if (auto&& pVariable = dynamic_cast<const SRSLVariable*>(pUnit)) {
                CollectAtomicFields(pVariable->pExpr);
            }
            else if (auto&& pSubTree = dynamic_cast<const SRSLLexicalTree*>(pUnit)) {
                CollectAtomicFields(pSubTree);
            }
            else if (auto&& pFunction = dynamic_cast<const SRSLFunction*>(pUnit)) {
                CollectAtomicFields(pFunction->pLexicalTree);
            }
            else if (auto&& pIfStatement = dynamic_cast<const SRSLIfStatement*>(pUnit)) {
                CollectAtomicFields(pIfStatement->pExpr);
                CollectAtomicFields(pIfStatement->pLexicalTree);
            }
            else if (auto&& pForStatement = dynamic_cast<const SRSLForStatement*>(pUnit)) {
                CollectAtomicFields(pForStatement->pCondition);
                CollectAtomicFields(pForStatement->pExpr);
                CollectAtomicFields(pForStatement->pLexicalTree);
            }
            else if (auto&& pWhileStatement = dynamic_cast<const SRSLWhileStatement*>(pUnit)) {
                CollectAtomicFields(pWhileStatement->pCondition);
                CollectAtomicFields(pWhileStatement->pLexicalTree);
            }
            else if (auto&& pReturn = dynamic_cast<const SRSLReturn*>(pUnit)) {
                CollectAtomicFields(pReturn->pExpr);
            }
        }
    }

    bool WGSLGenerator::IsAtomicAccess(const SRSLExpr* pExpr) const {
        if (!pExpr || m_atomicFields.empty() || m_isAtomicPointer) {
            return false;
        }

        if (pExpr->isArray && pExpr->args.size() == 2 && pExpr->args[0] && pExpr->args[0]->args.empty()) {
            return m_atomicFields.count(pExpr->args[0]->token) > 0 && !IsLocalVariable(pExpr->args[0]->token);
        }

        if (!pExpr->isCall && !pExpr->isArray && pExpr->args.empty() && m_atomicFields.count(pExpr->token) > 0 && !IsLocalVariable(pExpr->token)) {
            return WGSLDetail::VectorSize(InferExprType(pExpr)) == 1;
        }

        return false;
    }

    void WGSLGenerator::AppendConverted(SR_UTILS_NS::String& code, const SRSLExpr* pExpr, SR_UTILS_NS::StringView targetType) const {
        const SR_UTILS_NS::StringView sourceType = InferExprType(pExpr);
        const char sourceKind = WGSLDetail::ScalarKind(sourceType);
        const char targetKind = WGSLDetail::ScalarKind(targetType);

        /// отрицательная константа не представима в u32: GLSL переинтерпретирует биты
        if (targetKind == 'u' && WGSLDetail::VectorSize(targetType) == 1 && IsNegativeLiteral(pExpr)) {
            code += "bitcast<u32>(i32(";
            AppendExpression(code, pExpr);
            code += "))";
            return;
        }

        const bool isConvertible = sourceKind != 0 && targetKind != 0 && sourceKind != 'b' && targetKind != 'b';
        if (!isConvertible || sourceKind == targetKind || IsAbstractLiteral(pExpr)) {
            AppendExpression(code, pExpr);
            return;
        }

        const uint32_t size = WGSLDetail::VectorSize(sourceType);
        CodeGenDetail::Append(code, WGSLDetail::MakeNumericType(targetKind, size), "(");
        AppendExpression(code, pExpr);
        code += ")";
    }

    void WGSLGenerator::AppendBinaryOperation(SR_UTILS_NS::String& code, SR_UTILS_NS::StringView operation, const SRSLExpr* pLeft, const SRSLExpr* pRight) const {
        const SR_UTILS_NS::StringView leftType = InferExprType(pLeft);
        const SR_UTILS_NS::StringView rightType = InferExprType(pRight);
        const char leftKind = WGSLDetail::ScalarKind(leftType);
        const char rightKind = WGSLDetail::ScalarKind(rightType);

        const bool isShift = operation == "<<" || operation == ">>";
        const bool isLogical = operation == "&&" || operation == "||" || operation == "^^";
        const bool isEquality = operation == "==" || operation == "!=";

        SR_UTILS_NS::StringView leftTarget;
        SR_UTILS_NS::StringView rightTarget;

        if (isShift) {
            /// величина сдвига в WGSL всегда беззнаковая
            if (rightKind != 0 && rightKind != 'u') {
                rightTarget = WGSLDetail::MakeNumericType('u', WGSLDetail::VectorSize(rightType));
            }
        }
        else if (!isLogical && leftKind != 0 && rightKind != 0 && leftKind != rightKind && leftKind != 'b' && rightKind != 'b') {
            const char kind = GetPromotedKind(leftKind, rightKind);
            if (leftKind != kind) {
                leftTarget = WGSLDetail::MakeNumericType(kind, WGSLDetail::VectorSize(leftType));
            }
            if (rightKind != kind) {
                rightTarget = WGSLDetail::MakeNumericType(kind, WGSLDetail::VectorSize(rightType));
            }
        }

        if (!isLogical && leftKind == 'u' && IsNegativeLiteral(pRight)) {
            rightTarget = "u32";
        }
        if (!isLogical && rightKind == 'u' && IsNegativeLiteral(pLeft)) {
            leftTarget = "u32";
        }

        const bool isVectorEquality = isEquality && (WGSLDetail::VectorSize(leftType) > 1 || WGSLDetail::VectorSize(rightType) > 1);
        if (isVectorEquality) {
            code += operation == "==" ? "all(" : "any(";
        }

        code += "(";

        if (leftTarget.empty()) {
            AppendExpression(code, pLeft);
        }
        else {
            AppendConverted(code, pLeft, leftTarget);
        }

        code += " ";
        code += operation == "^^" ? SR_UTILS_NS::StringView("!=") : operation;
        code += " ";

        if (rightTarget.empty()) {
            AppendExpression(code, pRight);
        }
        else if (isShift && IsAbstractLiteral(pRight)) {
            AppendExpression(code, pRight);
            code += "u";
        }
        else {
            AppendConverted(code, pRight, rightTarget);
        }

        code += ")";

        if (isVectorEquality) {
            code += ")";
        }
    }

    const SRSLFunction* WGSLGenerator::ResolveFunction(const SRSLExpr* pCall) const {
        if (!m_pCurrentShader || !pCall || !pCall->isCall) {
            return nullptr;
        }

        const SRSLFunction* pFallback = nullptr;
        const SRSLFunction* pByCount = nullptr;

        for (auto&& pUnit : m_pCurrentShader->GetAnalyzedTree()->pLexicalTree->lexicalTree) {
            auto&& pFunction = dynamic_cast<const SRSLFunction*>(pUnit);
            if (!pFunction || !pFunction->pName || pFunction->pName->token != pCall->token) {
                continue;
            }

            if (!pFallback) {
                pFallback = pFunction;
            }

            if (pFunction->args.size() != pCall->args.size()) {
                continue;
            }

            if (!pByCount) {
                pByCount = pFunction;
            }

            bool isMatched = true;
            for (SR_UTILS_NS::SizeType i = 0; i < pFunction->args.size() && isMatched; ++i) {
                if (!pFunction->args[i]->pType) {
                    continue;
                }
                const SR_UTILS_NS::String parameterType = GetVariableType(pFunction->args[i]);
                const SR_UTILS_NS::StringView argumentType = InferExprType(pCall->args[i]);
                if (!argumentType.empty() && !parameterType.empty() && parameterType != argumentType) {
                    isMatched = WGSLDetail::VectorSize(parameterType) == WGSLDetail::VectorSize(argumentType)
                        && WGSLDetail::VectorSize(parameterType) > 0 && IsAbstractLiteral(pCall->args[i]);
                }
            }

            if (isMatched) {
                return pFunction;
            }
        }

        return pByCount ? pByCount : pFallback;
    }

    bool WGSLGenerator::TryAppendSwizzleAssignment(SR_UTILS_NS::String& code, const SRSLExpr* pExpr, int32_t deep) const {
        if (!pExpr || pExpr->args.size() != 2 || (pExpr->token != "=" && !WGSLDetail::IsCompoundAssignment(pExpr->token))) {
            return false;
        }

        const SRSLExpr* pTarget = pExpr->args[0];
        if (!pTarget || pTarget->token != "." || pTarget->args.size() != 2 || !pTarget->args[1]) {
            return false;
        }

        const SR_UTILS_NS::StringView swizzle = pTarget->args[1]->token;
        if (swizzle.size() < 2 || !WGSLDetail::IsSwizzle(swizzle) || WGSLDetail::VectorSize(InferExprType(pTarget->args[0])) < 2) {
            return false;
        }

        const SR_UTILS_NS::StringView valueType = WGSLDetail::MakeNumericType(WGSLDetail::ScalarKind(InferExprType(pTarget->args[0])), static_cast<uint32_t>(swizzle.size()));

        /// WGSL разрешает присваивать только одной компоненте вектора: значение раскладывается по компонентам
        CodeGenDetail::Append(code, GenerateTab(deep), "{\n", GenerateTab(deep + 1), "let _sr_swizzle : ", valueType, " = ");
        if (pExpr->token == "=") {
            AppendConverted(code, pExpr->args[1], valueType);
        }
        else {
            const SR_UTILS_NS::StringView operation = pExpr->token.ToStringView().substr(0, pExpr->token.size() - 1);
            AppendBinaryOperation(code, operation, pTarget, pExpr->args[1]);
        }
        code += ";\n";

        static constexpr char components[] = { 'x', 'y', 'z', 'w' };
        for (SR_UTILS_NS::SizeType i = 0; i < swizzle.size(); ++i) {
            code += GenerateTab(deep + 1);
            AppendExpression(code, pTarget->args[0]);
            CodeGenDetail::Append(code, ".", components[WGSLDetail::SwizzleIndex(swizzle[i])], " = _sr_swizzle");
            if (valueType != "f32" && valueType != "i32" && valueType != "u32" && valueType != "bool") {
                CodeGenDetail::Append(code, ".", components[i]);
            }
            code += ";\n";
        }

        CodeGenDetail::Append(code, GenerateTab(deep), "}");
        return true;
    }

    void WGSLGenerator::AppendExpression(SR_UTILS_NS::String& code, const SRSLExpr* expression, int32_t deep) const {
        SR_TRACY_ZONE;
        if (!expression) {
            return;
        }
        code += GenerateTab(deep);

        auto&& token = expression->token;
        auto&& args = expression->args;

        if (auto&& hoisted = m_hoistedIncrements.find(expression); hoisted != m_hoistedIncrements.end()) {
            code += hoisted->second;
            return;
        }

        if (IsAtomicAccess(expression)) {
            code += "atomicLoad(&";
            m_isAtomicPointer = true;
            AppendExpression(code, expression);
            m_isAtomicPointer = false;
            code += ")";
            return;
        }

        if (m_isAtomicPointer && expression->isArray && args.size() == 2) {
            /// индекс элемента читается обычным образом, указатель - только на сам элемент
            m_isAtomicPointer = false;
            AppendExpression(code, args[0]);
            code += "[";
            AppendExpression(code, args[1]);
            code += "]";
            m_isAtomicPointer = true;
            return;
        }

        const bool isPlainNode = !expression->isCall && !expression->isArray && !expression->isList;

        if (isPlainNode && args.size() == 2 && !token.empty()) {
            static const SR_HTYPES_NS::FlatHashSet<SR_UTILS_NS::StringView> binaryOperations = {
                "+", "-", "*", "/", "%", "<", ">", "<=", ">=", "==", "!=", "&", "|", "^", "<<", ">>", "&&", "||", "^^"
            };
            if (binaryOperations.count(token.ToStringView()) > 0) {
                AppendBinaryOperation(code, token, args[0], args[1]);
                return;
            }
        }

        auto emit = [&](const SRSLExpr* child) { AppendExpression(code, child); };
        if (CodeGenDetail::AppendCommonExpression(code, expression, emit)) {
            return;
        }

        if (token == "." && args.size() == 2) {
            emit(args[0]);
            code += '.';
            const auto* member = args[1];
            if (member->args.empty()) {
                WGSLDetail::AppendIdentifier(code, member->token);
            } else {
                emit(member);
            }
            return;
        }

        if (isPlainNode && args.empty() && token != "++" && token != "--") {
            const auto field = m_fieldToQualified.find(token);
            if (field != m_fieldToQualified.end() && !IsLocalVariable(token)) {
                code += field->second;
            }
            else if (token.ToStringView().starts_with("gl_")) {
                WGSLDetail::AppendToken(code, token);
            }
            else {
                WGSLDetail::AppendIdentifier(code, token);
            }
            return;
        }

        AppendSpecialExpression(code, expression);
    }

    void WGSLGenerator::AppendSpecialExpression(SR_UTILS_NS::String& code, const SRSLExpr* pExpr) const {
        SR_TRACY_ZONE;

        // WGSL does not support prefix ++ / --. Convert to += 1 / -= 1.
        if (pExpr->token == "++" || pExpr->token == "--") {
            const SR_UTILS_NS::StringView op = (pExpr->token == "++") ? " += 1" : " -= 1";
            if (!pExpr->args.empty()) {
                // Post/prefix increment used as statement: var += 1
                AppendExpression(code, pExpr->args[0], 0);
                code += op;
            } else {
                // Standalone ++ / -- token (part of empty-token concatenation pair).
                // The parent expression with token=="" will combine this with the variable.
                code += (pExpr->token == "++") ? "__INC__" : "__DEC__";
            }
        } else if (pExpr->isCall) {
            const SR_UTILS_NS::String& rawToken = pExpr->token;
            const SR_UTILS_NS::StringView funcName = WGSLDetail::ReplaceToken(rawToken);
            auto&& args = pExpr->args;

            auto appendArguments = [&](SR_UTILS_NS::SizeType from) {
                for (SR_UTILS_NS::SizeType i = from; i < args.size(); ++i) {
                    if (i > from) {
                        code += ", ";
                    }
                    AppendExpression(code, args[i]);
                }
            };

            if (rawToken == "mod" && args.size() == 2) {
                code += "((";
                const auto leftBegin = code.size();
                AppendExpression(code, args[0]);
                const auto leftSize = code.size() - leftBegin;
                code += ") - (";
                const auto rightBegin = code.size();
                AppendExpression(code, args[1]);
                const auto rightSize = code.size() - rightBegin;
                code += ") * floor((";
                CodeGenDetail::AppendRange(code, leftBegin, leftSize);
                code += ") / (";
                CodeGenDetail::AppendRange(code, rightBegin, rightSize);
                code += ")))";
            }
            // ---- texture() / textureLod() → inject sampler argument ----
            // WGSL requires an explicit sampler: textureSample(tex, tex_sampler, uv)
            // SRSL/GLSL calls: texture(tex, uv)  or  textureLod(tex, uv, lod)
            else if ((rawToken == "texture" || rawToken == "textureLod") && args.size() >= 2) {
                SR_UTILS_NS::String texName = GenerateExpression(args[0], 0);

                const SR_UTILS_NS::StringView textureType = InferExprType(args[0]);
                if (textureType == "texture_depth_2d_array") {
                    const SR_UTILS_NS::String coords = GenerateExpression(args[1], 0);
                    const SR_UTILS_NS::String level = rawToken == "textureLod" && args.size() >= 3
                                                          ? "i32(" + GenerateExpression(args[2], 0) + ")"
                                                          : "0";
                    CodeGenDetail::Append(code, "vec4<f32>(textureLoad(", texName, ", vec2<i32>(min(vec2<f32>((",
                                          coords, ").x, 1.0 - (", coords, ").y) * vec2<f32>(textureDimensions(",
                                          texName, ")), vec2<f32>(textureDimensions(", texName, ")) - vec2<f32>(1.0)))",
                                          ", i32((", coords, ").z), ", level, "))");
                    return;
                }

                /// у входного аттачмента нет сэмплера
                if (rawToken == "textureLod" && m_attachmentSamplerNames.count(texName) > 0) {
                    const SR_UTILS_NS::String coords = GenerateExpression(args[1], 0);
                    const SR_UTILS_NS::String level =
                        args.size() >= 3 ? "i32(" + GenerateExpression(args[2], 0) + ")" : "0";
                    CodeGenDetail::Append(code, "textureLoad(", texName, ", clamp(vec2<i32>((", coords,
                                          ") * vec2<f32>(textureDimensions(", texName, ", ", level,
                                          "))), vec2<i32>(0), vec2<i32>(textureDimensions(", texName, ", ", level,
                                          ")) - vec2<i32>(1))", ", ", level, ")");
                    return;
                }

                const bool hasBias = rawToken == "texture" && args.size() >= 3;
                const bool forceExplicitLod = rawToken == "texture" && m_forceExplicitTextureLod;

                SR_UTILS_NS::StringView sampleFunction = funcName;
                if (forceExplicitLod) {
                    sampleFunction = "textureSampleLevel";
                }
                else if (hasBias) {
                    sampleFunction = "textureSampleBias";
                }

                auto appendLevel = [&]() {
                    if (rawToken == "textureLod" && args.size() >= 3) {
                        code += ", f32(";
                        AppendExpression(code, args[2]);
                        code += ")";
                    }
                    else if (forceExplicitLod) {
                        code += ", 0.0";
                    }
                    else if (hasBias) {
                        code += ", f32(";
                        AppendExpression(code, args[2]);
                        code += ")";
                    }
                };

                if (textureType.find("texture_2d_array") != SR_UTILS_NS::String::npos) {
                    const SR_UTILS_NS::String coords = GenerateExpression(args[1], 0);
                    CodeGenDetail::Append(code, sampleFunction, "(", texName, ", ", texName, "_sampler", ", (", coords,
                                          ").xy, i32((", coords, ").z)");
                    appendLevel();
                    code += ")";
                    return;
                }

                // textureSample(tex, tex_sampler, uv [, lod])
                CodeGenDetail::Append(code, sampleFunction, "(", texName, ", ", texName, "_sampler, ");
                AppendExpression(code, args[1]);
                appendLevel();
                code += ")";
            }
            // ---- textureSize(tex, lod) → textureDimensions(tex, lod) ----
            // GLSL возвращает знаковый вектор, WGSL - беззнаковый; у массива текстур слои отдельно
            else if (rawToken == "textureSize" && !args.empty()) {
                SR_UTILS_NS::String texName = GenerateExpression(args[0], 0);
                const SR_UTILS_NS::StringView textureType = InferExprType(args[0]);
                const bool isArray = textureType.find("array") != SR_UTILS_NS::StringView::npos;
                const bool isVolume = textureType.find("3d") != SR_UTILS_NS::StringView::npos;

                code += isArray || isVolume ? "vec3<i32>(" : "vec2<i32>(";
                if (isArray) {
                    code += "vec3<u32>(";
                }
                CodeGenDetail::Append(code, "textureDimensions(", texName);
                if (args.size() >= 2) {
                    code += ", ";
                    AppendExpression(code, args[1]);
                }
                code += ")";
                if (isArray) {
                    CodeGenDetail::Append(code, ", textureNumLayers(", texName, "))");
                }
                code += ")";
            }
            else if (rawToken == "texelFetch" && args.size() >= 2) {
                CodeGenDetail::Append(code, "textureLoad(");
                appendArguments(0);
                if (args.size() == 2) {
                    code += ", 0";
                }
                code += ")";
            }
            // ---- inverse(m) → sr_inverseN(m) ----
            // В WGSL нет встроенной inverse(), поэтому подставляем свою реализацию,
            // выбирая её по выведенному типу аргумента.
            else if (rawToken == "inverse" && args.size() == 1) {
                uint32_t dimension = WGSLDetail::SquareMatrixDimension(InferExprType(args[0]));
                if (dimension == 0) {
                    dimension = 4; /// самый частый случай, если тип вывести не удалось
                }
                const SR_UTILS_NS::StringView helper = WGSLDetail::InverseHelperName(dimension);
                m_inverseHelpers[dimension - 2] = true;
                code += helper;
                code += "(";
                AppendExpression(code, args[0], 0);
                code += ")";
            }
            else if (rawToken.ToStringView().starts_with("atomic") && !args.empty()) {
                const bool isCompareSwap = rawToken == "atomicCompSwap";
                const SR_UTILS_NS::StringView atomicType = InferExprType(args[0]);

                code += isCompareSwap ? SR_UTILS_NS::StringView("atomicCompareExchangeWeak") : SR_UTILS_NS::StringView(rawToken);
                code += "(&";
                m_isAtomicPointer = true;
                AppendExpression(code, args[0]);
                m_isAtomicPointer = false;

                for (SR_UTILS_NS::SizeType i = 1; i < args.size(); ++i) {
                    code += ", ";
                    AppendConverted(code, args[i], atomicType);
                }

                code += ")";
                if (isCompareSwap) {
                    code += ".old_value";
                }
            }
            else if (rawToken == "atan" && args.size() == 1) {
                code += "atan(";
                AppendExpression(code, args[0]);
                code += ")";
            }
            else if ((rawToken == "lessThan" || rawToken == "lessThanEqual" || rawToken == "greaterThan" || rawToken == "greaterThanEqual"
                     || rawToken == "equal" || rawToken == "notEqual") && args.size() == 2) {
                SR_UTILS_NS::StringView operation = "==";
                if (rawToken == "lessThan") {
                    operation = "<";
                }
                else if (rawToken == "lessThanEqual") {
                    operation = "<=";
                }
                else if (rawToken == "greaterThan") {
                    operation = ">";
                }
                else if (rawToken == "greaterThanEqual") {
                    operation = ">=";
                }
                else if (rawToken == "notEqual") {
                    operation = "!=";
                }
                code += "(";
                AppendExpression(code, args[0]);
                CodeGenDetail::Append(code, " ", operation, " ");
                AppendExpression(code, args[1]);
                code += ")";
            }
            else if (rawToken == "not" && args.size() == 1) {
                code += "(!";
                AppendExpression(code, args[0]);
                code += ")";
            }
            else if ((rawToken == "floatBitsToInt" || rawToken == "floatBitsToUint" || rawToken == "intBitsToFloat" || rawToken == "uintBitsToFloat") && args.size() == 1) {
                CodeGenDetail::Append(code, "bitcast<", InferExprType(pExpr), ">(");
                AppendExpression(code, args[0]);
                code += ")";
            }
            // ---- matN(x) с одним аргументом ----
            // В WGSL нет ни конструктора матрицы из матрицы другого размера, ни из скаляра.
            else if (args.size() == 1 &&
                     (rawToken == "mat2" || rawToken == "mat3" || rawToken == "mat4" || rawToken == "mat2x2" ||
                      rawToken == "mat3x3" || rawToken == "mat4x4")) {
                const uint32_t target = static_cast<uint32_t>(rawToken[3] - '0');
                const SR_UTILS_NS::StringView argType = InferExprType(args[0]);
                const uint32_t source = WGSLDetail::SquareMatrixDimension(argType);

                if (source == target) {
                    /// тип уже совпадает — конструктор не нужен
                    AppendExpression(code, args[0]);
                } else if (source != 0) {
                    const SR_UTILS_NS::StringView helper = WGSLDetail::MatrixCastHelperName(target, source);
                    m_matrixCastHelpers[target - 2][source - 2] = true;
                    CodeGenDetail::Append(code, helper, "(");
                    AppendExpression(code, args[0]);
                    code += ')';
                } else if (WGSLDetail::IsScalarType(argType) || WGSLDetail::IsNumericLiteral(args[0]->token)) {
                    const SR_UTILS_NS::StringView helper = WGSLDetail::MatrixDiagonalHelperName(target);
                    m_diagonalHelpers[target - 2] = true;
                    CodeGenDetail::Append(code, helper, "(f32(");
                    AppendExpression(code, args[0]);
                    code += "))";
                } else if (target < 4) {
                    /// тип неизвестен: усечение mat4 — самый частый случай (например mat3(MODEL_MATRIX))
                    const SR_UTILS_NS::StringView helper = WGSLDetail::MatrixCastHelperName(target, 4);
                    m_matrixCastHelpers[target - 2][4 - 2] = true;
                    CodeGenDetail::Append(code, helper, "(");
                    AppendExpression(code, args[0]);
                    code += ')';
                } else {
                    const SR_UTILS_NS::StringView helper = WGSLDetail::MatrixDiagonalHelperName(target);
                    m_diagonalHelpers[target - 2] = true;
                    CodeGenDetail::Append(code, helper, "(f32(");
                    AppendExpression(code, args[0]);
                    code += "))";
                }
            }
            else if (WGSLDetail::VectorSize(funcName) > 0 && funcName != rawToken) {
                const SR_UTILS_NS::StringView targetType = funcName;
                const char targetKind = WGSLDetail::ScalarKind(targetType);

                /// отрицательная константа не представима в u32: GLSL переинтерпретирует биты
                if (targetType == "u32" && args.size() == 1 && args[0]->args.size() == 1 && args[0]->token == "-" && IsAbstractLiteral(args[0])) {
                    code += "bitcast<u32>(i32(";
                    AppendExpression(code, args[0]);
                    code += "))";
                    return;
                }

                /// GLSL обрезает вектор при конструировании меньшего: vec3(v4)
                if (args.size() == 1 && WGSLDetail::VectorSize(targetType) > 1) {
                    const SR_UTILS_NS::StringView argumentType = InferExprType(args[0]);
                    const uint32_t argumentSize = WGSLDetail::VectorSize(argumentType);
                    if (argumentSize > WGSLDetail::VectorSize(targetType)) {
                        static constexpr SR_UTILS_NS::StringView truncations[] = { "", "", ".xy", ".xyz" };
                        CodeGenDetail::Append(code, targetType, "((");
                        AppendExpression(code, args[0]);
                        CodeGenDetail::Append(code, ")", truncations[WGSLDetail::VectorSize(targetType) - 1], ")");
                        return;
                    }
                }

                WGSLDetail::AppendIdentifier(code, funcName);
                code += '(';
                for (SR_UTILS_NS::SizeType i = 0; i < args.size(); ++i) {
                    if (i > 0) {
                        code += ", ";
                    }

                    const SR_UTILS_NS::StringView argumentType = InferExprType(args[i]);
                    if (args.size() > 1 && WGSLDetail::ScalarKind(argumentType) != targetKind && WGSLDetail::ScalarKind(argumentType) != 0) {
                        AppendConverted(code, args[i], WGSLDetail::MakeNumericType(targetKind, WGSLDetail::VectorSize(argumentType)));
                    }
                    else {
                        AppendExpression(code, args[i]);
                    }
                }
                code += ')';
            }
            else {
                const SRSLFunction* pCalledFunction = ResolveFunction(pExpr);

                if (pCalledFunction) {
                    code += GetFunctionName(pCalledFunction);
                }
                else {
                    WGSLDetail::AppendIdentifier(code, funcName);
                }

                code += '(';
                for (uint32_t i = 0; i < args.size(); ++i) {
                    const auto argumentBegin = code.size();

                    const SRSLVariable* pParameter = pCalledFunction && i < pCalledFunction->args.size() ? pCalledFunction->args[i] : nullptr;
                    m_tmpBuffer.clear();
                    const SR_UTILS_NS::StringView rawParameterType = pParameter && pParameter->pType ? pParameter->pType->ToString(0, m_tmpBuffer) : SR_UTILS_NS::StringView();
                    const bool isSamplerParameter = rawParameterType == "sampler2D" || rawParameterType == "sampler2DArray" || rawParameterType == "sampler2DArrayDepth" ||
                        rawParameterType == "sampler3D" || rawParameterType == "samplerCube" || rawParameterType == "sampler2DShadow";

                    if (pParameter && !isSamplerParameter) {
                        AppendConverted(code, args[i], GetVariableType(pParameter));
                    }
                    else {
                        AppendExpression(code, args[i]);
                    }

                    const auto argumentSize = code.size() - argumentBegin;
                    if (isSamplerParameter) {
                        code += ", ";
                        CodeGenDetail::AppendRange(code, argumentBegin, argumentSize);
                        code += "_sampler";
                    }
                    if (i + 1 < args.size()) {
                        code += ", ";
                    }
                }
                code += ")";
            }
        } else if (pExpr->isArray) {
            if (pExpr->args.size() == 1) {
                // array type declaration `type[]` → handled elsewhere; here it's indexing with no index (shouldn't
                // happen)
                AppendExpression(code, pExpr->args[0], 0);
                code += "[]";
            }

            else {
                SRHalt("WGSLGenerator::GenerateExpression() : invalid array expression!");
            }
        } else if (pExpr->isList) {
            // Struct/array literal: use the type constructor style if we know the type,
            // otherwise emit as WGSL array<> initializer via array()
            code += "array(";
            for (uint32_t i = 0; i < pExpr->args.size(); ++i) {
                AppendExpression(code, pExpr->args.at(i));
                if (i + 1 < pExpr->args.size()) {
                    code += ", ";
                }
            }
            code += ")";
        }

        else if (pExpr->args.size() >= 2 && (pExpr->token == "=" || WGSLDetail::IsCompoundAssignment(pExpr->token))) {
            // WGSL does NOT support compound-assignment operators on swizzles (e.g. offset.xyz /= offset.w is illegal).
            // To be safe, always expand every compound-assignment a OP= b → a = a OP b.
            const SR_UTILS_NS::StringView targetType = InferExprType(pExpr->args[0]);

            if (pExpr->token == "=" && IsAtomicAccess(pExpr->args[0])) {
                code += "atomicStore(&";
                m_isAtomicPointer = true;
                AppendExpression(code, pExpr->args[0]);
                m_isAtomicPointer = false;
                code += ", ";
                AppendConverted(code, pExpr->args[1], targetType);
                code += ")";
                return;
            }

            AppendExpression(code, pExpr->args[0], 0);
            code += " = ";
            if (WGSLDetail::IsCompoundAssignment(pExpr->token)) {
                const auto baseOp = pExpr->token.ToStringView().substr(0, pExpr->token.size() - 1);
                const char resultKind = WGSLDetail::ScalarKind(targetType);
                const char rightKind = WGSLDetail::ScalarKind(InferExprType(pExpr->args[1]));
                const bool isNarrowing = resultKind != 0 && rightKind != 0 && GetPromotedKind(resultKind, rightKind) != resultKind && baseOp != "<<" && baseOp != ">>";
                if (isNarrowing) {
                    CodeGenDetail::Append(code, targetType, "(");
                }
                AppendBinaryOperation(code, baseOp, pExpr->args[0], pExpr->args[1]);
                if (isNarrowing) {
                    code += ")";
                }
            }
            else {
                AppendConverted(code, pExpr->args[1], targetType);
            }
        } else if (pExpr->args.size() == 2 && pExpr->token.empty()) {
            // Concatenation: used for prefix/postfix ++/-- patterns like { "++", i } or { i, "++" }
            // WGSL doesn't support ++ / --, so we detect and convert to += 1 / -= 1
            const SR_UTILS_NS::String left = GenerateExpression(pExpr->args[0], 0);
            const SR_UTILS_NS::String right = GenerateExpression(pExpr->args[1], 0);

            if (left == "__INC__") {
                CodeGenDetail::Append(code, right, " += 1");
            } else if (left == "__DEC__") {
                CodeGenDetail::Append(code, right, " -= 1");
            } else if (right == "__INC__") {
                CodeGenDetail::Append(code, left, " += 1");
            } else if (right == "__DEC__") {
                CodeGenDetail::Append(code, left, " -= 1");
            } else {
                CodeGenDetail::Append(code, left, right);
            }
        }

        else if (pExpr->args.size() == 2 && pExpr->token == "?") {
            const auto* colon = pExpr->args[1];
            code += "select(";
            if (colon && colon->token == ":" && colon->args.size() == 2) {
                AppendExpression(code, colon->args[1]);
                code += ", ";
                AppendExpression(code, colon->args[0]);
            } else {
                const auto begin = code.size();
                AppendExpression(code, pExpr->args[1]);
                const auto size = code.size() - begin;
                code += ", ";
                CodeGenDetail::AppendRange(code, begin, size);
            }
            code += ", ";
            AppendExpression(code, pExpr->args[0]);
            code += ')';
        } else if (pExpr->args.size() == 2 && pExpr->token == ":") {
            const auto* question = pExpr->args[0];
            if (question && question->token == "?" && question->args.size() == 2) {
                const SR_UTILS_NS::StringView trueType = InferExprType(question->args[1]);
                const SR_UTILS_NS::StringView falseType = InferExprType(pExpr->args[1]);
                const char trueKind = WGSLDetail::ScalarKind(trueType);
                const char falseKind = WGSLDetail::ScalarKind(falseType);
                const char kind = trueKind != 0 && falseKind != 0 && trueKind != 'b' && falseKind != 'b' ? GetPromotedKind(trueKind, falseKind) : 0;

                code += "select(";
                if (kind != 0) {
                    AppendConverted(code, pExpr->args[1], WGSLDetail::MakeNumericType(kind, WGSLDetail::VectorSize(falseType)));
                    code += ", ";
                    AppendConverted(code, question->args[1], WGSLDetail::MakeNumericType(kind, WGSLDetail::VectorSize(trueType)));
                }
                else {
                    AppendExpression(code, pExpr->args[1]);
                    code += ", ";
                    AppendExpression(code, question->args[1]);
                }
                code += ", ";
                AppendExpression(code, question->args[0]);
                code += ')';
            } else {
                AppendExpression(code, pExpr->args[0]);
            }
        } else if (pExpr->args.size() == 2) {
            code += "(";
            AppendExpression(code, pExpr->args[0], 0);
            code += " ";
            code += WGSLDetail::ReplaceToken(pExpr->token);
            code += " ";
            AppendExpression(code, pExpr->args[1], 0);
            code += ")";
        }

        return;
    }

} // namespace SR_SRSL_NS
