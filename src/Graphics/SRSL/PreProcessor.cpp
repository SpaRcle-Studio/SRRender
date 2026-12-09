//
// Created by Monika on 05.08.2023.
//

#include <Graphics/SRSL/PreProcessor.h>
#include <Graphics/SRSL/MathExpression.h>
#include <Graphics/SRSL/Evaluator.h>

#include <Utils/Memory/MemoryLiterals.h>
#include <Utils/Memory/Allocator.h>
#include <Utils/Lexer/Lexer.h>
#include <Utils/Resources/ResourceManager.h>

namespace SR_SRSL_NS {
    using SRSLResult = SR_UTILS_NS::LexerDetails::LexerResult;
    using SRSLReturnCode = SR_UTILS_NS::LexerDetails::LexerReturnCode;
    using Lexem = SR_UTILS_NS::LexerDetails::Lexem;
    using LexemKind = SR_UTILS_NS::LexerDetails::LexemKind;

    SRSLPreProcessor::OutResult SRSLPreProcessor::Process(SR_UTILS_NS::IAllocator* pAllocator, SR_UTILS_NS::Vector<Lexem>&& lexems, Includes& includes, ShaderParams& params) {
        SR_TRACY_ZONE;

        Clear();

        m_pAllocator = pAllocator;
        m_lexems = SR_UTILS_NS::Exchange(lexems, { });
        m_includes = std::move(includes);
        m_params = &params;

        {
            SR_TRACY_ZONE_N("Process lexems");
            while (InBounds() && !IsHasErrors()) {
                ProcessMain();
            }
        }

        if (!IsHasErrors() && (m_ifStack.size() > 1 || m_deadBranches > 0)) {
            m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::UnexceptedError).SetDescription("Unterminated #if/#ifdef/#ifndef!"));
        }

        if (!IsHasErrors() && m_state != PPState::Idle) {
            m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::UnexceptedError).SetDescription("Incomplete preprocessor directive at the end of file!"));
        }

        includes = std::move(m_includes);
        for (auto&& include : includes) {
            SRAssert(!include.name.ToStringView().starts_with(CoreResLoader::GetResPath()));
        }

        {
            SR_TRACY_ZONE_N("Remove macro end lexems");
            std::erase_if(m_lexems, [](const Lexem& lexem) {
                return lexem.kind == LexemKind::MacroEnd;
            });
        }

        return std::make_pair(SR_UTILS_NS::Exchange(m_lexems, { }), std::move(m_result));
    }

    void SRSLPreProcessor::Clear() {
        m_currentLexem = 0;
        m_deadBranches = 0;
        m_lexems.clear();
        m_result = SRSLResult();
        m_state = PPState::Idle;
        m_ifStack = {};
        m_ifStack.emplace_back(true);
        m_ifTaken = {};
        m_ifTaken.emplace_back(true);
        m_includes.clear();
        m_include.clear();
    }

    const Lexem* SRSLPreProcessor::GetLexem(int64_t offset) const {
        if (m_currentLexem + offset < static_cast<int64_t>(m_lexems.size()) && m_currentLexem + offset >= 0) {
            return &m_lexems.at(m_currentLexem + offset);
        }

        return nullptr;
    }

    bool SRSLPreProcessor::InBounds() const noexcept {
        return m_currentLexem < m_lexems.size();
    }

    bool SRSLPreProcessor::IsHasErrors() const noexcept {
        return m_result.HasErrors();
    }

    const Lexem* SRSLPreProcessor::GetCurrentLexem() const {
        return GetLexem(0);
    }

    bool SRSLPreProcessor::ProcessConditionExpression(const Lexem& directive, bool& condition) {
        const int64_t startLexem = m_currentLexem;
        m_expressionLexems.clear();

        while (GetCurrentLexem() && GetCurrentLexem()->kind != LexemKind::MacroEnd) {
            m_expressionLexems.emplace_back(*GetCurrentLexem());
            m_currentLexem++;
        }

        m_lexems.erase(m_lexems.begin() + startLexem, m_lexems.begin() + m_currentLexem);
        m_currentLexem = startLexem;

        if (m_expressionLexems.empty()) {
            m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::EmptyExpression, &directive).SetDescription("Condition expected!"));
            return false;
        }

        auto&& [pExpr, result] = SRSLMathExpression::Instance().Analyze(m_pAllocator, m_expressionLexems);
        if (!pExpr || result.HasErrors() || result.processedLexems < m_expressionLexems.size()) {
            m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::InvalidExpression, &directive).SetDescription("Invalid preprocessor condition!"));
            return false;
        }

        if (!SRSLEvaluator::Instance().MacroEvaluate(pExpr, *m_params, condition)) {
            m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::InvalidExpression, &directive).SetDescription("Preprocessor condition cannot be evaluated!"));
            return false;
        }

        return true;
    }

    void SRSLPreProcessor::ProcessMain() {
        if (m_lexems[m_currentLexem].kind != LexemKind::Macro && m_state == PPState::Idle) {
            if (!m_ifStack.back()) {
                m_lexems.erase(m_lexems.begin() + m_currentLexem);
                return;
            }
        }

        switch (m_lexems[m_currentLexem].kind) {
            case LexemKind::Macro:
                if (m_state != PPState::Idle) {
                    m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::UnknownLexem, GetCurrentLexem()).SetDescription("Unexpected macro!"));
                    return;
                }
                m_state = PPState::MacroName;
                m_lexems.erase(m_lexems.begin() + m_currentLexem);
                break;
            case LexemKind::OpeningAngleBracket:
                if (m_state == PPState::IncludeOpen) {
                    m_state = PPState::IncludePath;
                    m_lexems.erase(m_lexems.begin() + m_currentLexem);
                    break;
                }
                ++m_currentLexem;
                break;
            case LexemKind::ClosingAngleBracket:
                if (m_state == PPState::IncludePath) {
                    m_state = PPState::Idle;
                    m_lexems.erase(m_lexems.begin() + m_currentLexem);

                    auto&& includePath = CoreResLoader::GetResPath().Concat(m_include);
                    if (!includePath.IsFile()) {
                        m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::IncludeNotExists, GetCurrentLexem())).SetDescription(m_include);
                        return;
                    }

                    SR_UTILS_NS::LexerDetails::LexerInclude& include = m_includes.emplace_back();
                    include.name = SR_EXCHANGE(m_include, {});
                    SRAssert(!include.name.ToStringView().starts_with(CoreResLoader::GetResPath()));

                    const auto fileIndex = static_cast<uint16_t>(m_includes.size() - 1);
                    auto&& lexems = SR_UTILS_NS::Lexer::Instance().Parse(m_pAllocator, 256, includePath, include.buffer, fileIndex);

                    m_lexems.insert(m_lexems.begin() + m_currentLexem, lexems.begin(), lexems.end());

                    break;
                }
                ++m_currentLexem;
                break;
            case LexemKind::Identifier:
                if (m_state == PPState::MacroName) {
                    std::string_view value = GetCurrentLexem()->value;
                    const bool isActive = m_ifStack.back();

                    if (isActive && value == "include") {
                        m_state = PPState::IncludeOpen;
                        m_lexems.erase(m_lexems.begin() + m_currentLexem);
                    }
                    else if (value == "define" || value == "undef") {
                        const Lexem directive = *GetCurrentLexem();
                        m_lexems.erase(m_lexems.begin() + m_currentLexem);
                        m_state = PPState::Idle;

                        if (!GetCurrentLexem() || GetCurrentLexem()->kind != LexemKind::Identifier) {
                            m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::WrongMacroName, &directive).SetDescription("Macro name expected!"));
                            return;
                        }

                        if (isActive && value == "define") {
                            m_params->AddDefine(GetCurrentLexem()->value);
                        }
                        else if (isActive) {
                            m_params->RemoveDefine(GetCurrentLexem()->value);
                        }

                        m_lexems.erase(m_lexems.begin() + m_currentLexem);
                    }
                    else if (value == "if" || value == "ifdef" || value == "ifndef")
                    {
                        if (!isActive) {
                            m_lexems.erase(m_lexems.begin() + m_currentLexem);
                            m_state = PPState::Idle;
                            ++m_deadBranches;
                            break;
                        }

                        const Lexem directive = *GetCurrentLexem();
                        m_state = PPState::Idle;
                        m_lexems.erase(m_lexems.begin() + m_currentLexem);

                        bool condition = false;

                        if (value == "if") {
                            if (!ProcessConditionExpression(directive, condition)) {
                                return;
                            }
                        }
                        else {
                            if (!GetCurrentLexem() || GetCurrentLexem()->kind != LexemKind::Identifier) {
                                m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::WrongMacroName, &directive).SetDescription("Macro name expected!"));
                                return;
                            }
                            condition = m_params->IsDefined(GetCurrentLexem()->value) == (value == "ifdef");
                            m_lexems.erase(m_lexems.begin() + m_currentLexem);
                        }

                        m_ifStack.emplace_back(condition);
                        m_ifTaken.emplace_back(condition);
                    }
                    else if (value == "elif" && m_deadBranches == 0) {
                        const Lexem directive = *GetCurrentLexem();
                        m_state = PPState::Idle;
                        if (m_ifStack.size() <= 1) {
                            m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::UnknownLexem, &directive).SetDescription("Unexpected elif!"));
                            return;
                        }
                        m_lexems.erase(m_lexems.begin() + m_currentLexem);

                        bool condition = false;
                        if (!ProcessConditionExpression(directive, condition)) {
                            return;
                        }

                        m_ifStack.back() = !m_ifTaken.back() && condition;
                        m_ifTaken.back() = m_ifTaken.back() || condition;
                    }
                    else if (value == "else" && m_deadBranches == 0) {
                        m_state = PPState::Idle;
                        if (m_ifStack.size() <= 1) {
                            m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::UnknownLexem, GetCurrentLexem()).SetDescription("Unexpected else!"));
                            return;
                        }
                        m_ifStack.back() = !m_ifTaken.back();
                        m_ifTaken.back() = true;
                        m_lexems.erase(m_lexems.begin() + m_currentLexem);
                    }
                    else if (value == "endif") {
                        if (m_deadBranches > 0) {
                            --m_deadBranches;
                            m_lexems.erase(m_lexems.begin() + m_currentLexem);
                            m_state = PPState::Idle;
                            break;
                        }

                        m_state = PPState::Idle;
                        if (m_ifStack.size() <= 1) {
                            m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::UnknownLexem, GetCurrentLexem()).SetDescription("Unexpected endif!"));
                            return;
                        }
                        m_ifStack.pop_back();
                        m_ifTaken.pop_back();
                        m_lexems.erase(m_lexems.begin() + m_currentLexem);
                    }
                    else if (m_ifStack.back()) {
                        m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::UnknownLexem, GetCurrentLexem()).SetDescription("Unknown macro! Macro: {}"_format(value)));
                    }
                    else {
                        m_lexems.erase(m_lexems.begin() + m_currentLexem);
                        m_state = PPState::Idle;
                    }
                    break;
                }
                SR_FALLTHROUGH;
            case LexemKind::Integer:
            case LexemKind::Plus:
            case LexemKind::Minus:
            case LexemKind::OpeningSquareBracket:
            case LexemKind::ClosingSquareBracket:
            case LexemKind::OpeningCurlyBracket:
            case LexemKind::ClosingCurlyBracket:
            case LexemKind::OpeningBracket:
            case LexemKind::ClosingBracket:
            case LexemKind::Exponentiation:
            case LexemKind::Assign:
            case LexemKind::Dot:
            case LexemKind::Comma:
            case LexemKind::Negation:
            case LexemKind::Semicolon:
            case LexemKind::Percent:
            case LexemKind::Divide:
                switch (m_state) {
                    case PPState::Idle: {
                        if (!m_ifStack.back()) {
                            m_lexems.erase(m_lexems.begin() + m_currentLexem);
                            break;
                        }
                        ++m_currentLexem;
                        break;
                    }
                    case PPState::IncludePath:
                        m_include += GetCurrentLexem()->value;
                        m_lexems.erase(m_lexems.begin() + m_currentLexem);
                        break;
                    default:
                        m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::UnknownLexem, GetCurrentLexem()));
                        return;
                }
                break;
            case LexemKind::MacroEnd:
                if (m_state != PPState::Idle) {
                    m_result.AddError(SR_UTILS_NS::LexerDetails::LexerMessage(SRSLReturnCode::UnexceptedLexem, GetLexem(-1)).SetDescription("Incomplete preprocessor directive!"));
                    return;
                }
                ++m_currentLexem;
                break;
            default:
                ++m_currentLexem;
                break;
        }
    }
}