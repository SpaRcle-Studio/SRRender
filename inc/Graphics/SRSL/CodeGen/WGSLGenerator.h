//
// Created by Monika on 11.04.2026.
//

#ifndef SR_ENGINE_WGSL_GENERATOR_INTERNAL_H
#define SR_ENGINE_WGSL_GENERATOR_INTERNAL_H

#include <Graphics/SRSL/CodeGen/Common.h>
#include <Graphics/SRSL/ShaderType.h>
#include <Graphics/SRSL/RefAnalyzer.h>

namespace SR_SRSL_NS {
    class SRSLUniformBlock;

    class WGSLGenerator : public CodeGenDetail::Context {
    public:
        WGSLGenerator() = default;
        ~WGSLGenerator() override = default;

    public:
        SR_NODISCARD SRSLCodeGenRes GenerateStages(SR_UTILS_NS::IAllocator* pAllocator, const SRSLShader* pShader) override;

    private:
        /// Entry-point function wrapper (adds @vertex / @fragment / @compute decorator in the caller).

        SR_UTILS_NS::String GenerateDependencies(const SRSLShader* pShader, ShaderStage stage);
        SR_UTILS_NS::String GenerateVertexStage(const SRSLShader* pShader);
        SR_UTILS_NS::String GenerateFragmentStage(const SRSLShader* pShader);
        SR_UTILS_NS::String GenerateComputeStage(const SRSLShader* pShader);

    private:
        struct TypeBinding {
            SR_UTILS_NS::String name;
            SR_UTILS_NS::String previous;
            bool existed = false;
        };
        class Scope {
        public:
            explicit Scope(const WGSLGenerator& generator)
                : m_generator(generator), m_types(generator.m_typeBindings.size()),
                  m_samplers(generator.m_samplerParameterNames.size()) {
                SR_TRACY_ZONE;
                ++m_generator.m_scopeDepth;
            }
            ~Scope() {
                SR_TRACY_ZONE;
                while (m_generator.m_typeBindings.size() > m_types) {
                    auto& binding = m_generator.m_typeBindings.back();
                    if (binding.existed) {
                        m_generator.m_variableTypes[binding.name] = std::move(binding.previous);
                    } else {
                        m_generator.m_variableTypes.erase(binding.name);
                    }
                    m_generator.m_typeBindings.pop_back();
                }
                m_generator.m_samplerParameterNames.resize(m_samplers);
                --m_generator.m_scopeDepth;
            }
            Scope(const Scope&) = delete;
            Scope& operator=(const Scope&) = delete;

        private:
            const WGSLGenerator& m_generator;
            size_t m_types;
            size_t m_samplers;
        };
        bool IsSamplerParameter(const SR_UTILS_NS::String& name) const {
            SR_TRACY_ZONE;
            for (const auto& parameter : m_samplerParameterNames) {
                if (parameter == name) {
                    return true;
                }
            }
            return false;
        }
        bool IsLocalVariable(const SR_UTILS_NS::String& name) const {
            SR_TRACY_ZONE;
            for (const auto& binding : m_typeBindings) {
                if (binding.name == name) {
                    return true;
                }
            }
            return false;
        }
        mutable SR_UTILS_NS::Vector<TypeBinding> m_typeBindings{&m_scratch};
        mutable uint32_t m_scopeDepth = 0;

        void AppendStatement(SR_UTILS_NS::String& code, const SRSLLexicalUnit* unit, int32_t deep,
                             SR_UTILS_NS::StringView returnCode, bool linewise) const;

        SR_NODISCARD SR_UTILS_NS::String GenerateConstants(const SRSLShader* pShader) const;

        /// Собирает таблицу типов (uniform/ssbo/push-constant поля, shared-переменные, атрибуты вершин,
        /// константы и возвращаемые типы функций), чтобы InferExprType() мог определять типы выражений.
        void CollectDeclaredTypes(const SRSLShader* pShader) const;

        /// Регистрирует тип переменной в таблице типов (имя -> WGSL тип).
        SR_UTILS_NS::StringView GetResourceType(SR_UTILS_NS::StringView type) const;
        mutable SR_UTILS_NS::Map<const CodeGenDetail::TypeDescription*, SR_UTILS_NS::String> m_arrayTypes;

        void RegisterVariableType(SR_UTILS_NS::StringView name, SR_UTILS_NS::StringView wgslType) const;

        /// WGSL-тип shared (межстадийной) переменной. Пустая строка, если тип не поддерживается.
        SR_NODISCARD SR_UTILS_NS::StringView GetSharedVariableType(const SRSLShader* pShader,
                                                               const SRSLVariable* pVariable) const;

        /// Пытается определить WGSL-тип выражения. Возвращает пустую строку, если тип неизвестен.
        SR_NODISCARD SR_UTILS_NS::StringView InferExprType(const SRSLExpr* pExpr) const;
        SR_NODISCARD SR_UTILS_NS::StringView InferStructFieldType(SR_UTILS_NS::StringView structType, SR_UTILS_NS::StringView field) const;
        SR_NODISCARD static SR_UTILS_NS::StringView InferLiteralType(SR_UTILS_NS::StringView token);
        SR_NODISCARD static char GetPromotedKind(char left, char right);
        /// Литерал без суффикса типа (или его отрицание): WGSL сам приводит его к типу второго операнда
        SR_NODISCARD static bool IsAbstractLiteral(const SRSLExpr* pExpr);

        /// WGSL-тип объявления с учетом размерностей и у имени, и у типа ("float[3] a", "float a[3]")
        SR_NODISCARD SR_UTILS_NS::String GetVariableType(const SRSLVariable* pVariable) const;

        /// Выбор перегрузки по числу и типам аргументов вызова
        SR_NODISCARD const SRSLFunction* ResolveFunction(const SRSLExpr* pCall) const;
        SR_NODISCARD SR_UTILS_NS::StringView GetFunctionName(const SRSLFunction* pFunction) const;
        void CollectFunctionNames(const SRSLShader* pShader) const;

        void HoistIncrements(SR_UTILS_NS::String& code, const SRSLExpr* pExpr, int32_t deep, bool isRoot) const;
        void CollectAtomicFields(const SRSLLexicalTree* pTree) const;
        void CollectAtomicFields(const SRSLExpr* pExpr) const;
        /// Чтение/запись скалярного элемента атомарного поля SSBO
        SR_NODISCARD bool IsAtomicAccess(const SRSLExpr* pExpr) const;
        SR_NODISCARD static bool IsNegativeLiteral(const SRSLExpr* pExpr);

        void AppendBinaryOperation(SR_UTILS_NS::String& code, SR_UTILS_NS::StringView operation, const SRSLExpr* pLeft, const SRSLExpr* pRight) const;
        void AppendConverted(SR_UTILS_NS::String& code, const SRSLExpr* pExpr, SR_UTILS_NS::StringView targetType) const;
        void AppendInitializer(SR_UTILS_NS::String& code, const SRSLExpr* pExpr, SR_UTILS_NS::StringView type) const;
        SR_NODISCARD bool TryAppendSwizzleAssignment(SR_UTILS_NS::String& code, const SRSLExpr* pExpr, int32_t deep) const;

        SR_NODISCARD SR_UTILS_NS::Vector<const SRSLVariable*> CollectUsedConstants(const SRSLShader* pShader) const;
        SR_NODISCARD SR_UTILS_NS::String GenerateModuleVariables(const SRSLShader* pShader) const;
        SR_NODISCARD SR_UTILS_NS::String GenerateMutableGlobalsInit(const SRSLShader* pShader, ShaderStage stage) const;
        SR_NODISCARD bool IsUsedInStage(const SRSLShader* pShader, ShaderStage stage, SR_UTILS_NS::StringView name) const;
        SR_NODISCARD bool IsUsedAnywhere(const SRSLShader* pShader, SR_UTILS_NS::StringView name) const;
        SR_NODISCARD static bool IsMutableGlobal(const SRSLVariable* pVariable);

        /// Генерирует тела вспомогательных функций (inverse, преобразования матриц и т.д.),
        /// которые были использованы при генерации кода. В WGSL нет этих встроенных функций.
        SR_NODISCARD SR_UTILS_NS::String GenerateHelperFunctions() const;

        /// Non-entry-point function (regular function body without stage decorator).

        void AppendVariable(SR_UTILS_NS::String& code, const SRSLVariable* pVariable, int32_t deep) const;

        void AppendLexicalTree(SR_UTILS_NS::String& code, const SRSLLexicalTree* pLexicalTree, int32_t deep,
                               SR_UTILS_NS::StringView returnCode = SR_UTILS_NS::StringView()) const;

        void AppendLexicalTree(SR_UTILS_NS::String& code, const SRSLLexicalTree* pLexicalTree, int32_t deep,
                               const SR_UTILS_NS::String& preCode, const SR_UTILS_NS::String& postCode,
                               SR_UTILS_NS::StringView returnCode = SR_UTILS_NS::StringView()) const;

        void AppendIfStatement(SR_UTILS_NS::String& code, const SRSLIfStatement* pIfStatement, int32_t deep,
                               SR_UTILS_NS::StringView returnCode) const;

        void AppendForStatement(SR_UTILS_NS::String& code, const SRSLForStatement* pForStatement, int32_t deep,
                                SR_UTILS_NS::StringView returnCode) const;

        void AppendWhileStatement(SR_UTILS_NS::String& code, const SRSLWhileStatement* pWhileStatement, int32_t deep,
                                  SR_UTILS_NS::StringView returnCode) const;

        void AppendStructure(SR_UTILS_NS::String& code, const SRSLStructureStatement* pStructure, int32_t deep) const;
        void AppendFunctionBody(SR_UTILS_NS::String& code, const SRSLFunction* pFunction, int32_t deep) const;

        void AppendFunction(SR_UTILS_NS::String& result, SRSLFunction* pFunction, const int32_t deep,
                            const SR_UTILS_NS::StringView& preArgs = {}, const SR_UTILS_NS::StringView& preCode = {},
                            const SR_UTILS_NS::StringView& postCode = {},
                            const SR_UTILS_NS::StringView& returnType = {});

        void AppendExpression(SR_UTILS_NS::String& code, const SRSLExpr* expression, int32_t deep = 0) const;
        void AppendSpecialExpression(SR_UTILS_NS::String& code, const SRSLExpr* expression) const;

        SR_NODISCARD SR_UTILS_NS::String GenerateExpression(const SRSLExpr* pExpr, int32_t deep) const;
        SR_NODISCARD SR_UTILS_NS::String GenerateVariable(const SRSLVariable* pVariable, int32_t deep) const;

        SR_NODISCARD SR_UTILS_NS::String GenerateStructure(const SRSLStructureStatement* pStructure, int32_t deep) const;

        SR_NODISCARD SR_UTILS_NS::String GenerateUniforms(const SRSLShader* pShader) const;


    private:
        /// Set for the duration of a GenerateStages() call so that GenerateExpression()
        /// can look up sampler names when rewriting texture() calls.
        const SRSLShader* m_pCurrentShader = nullptr;
        SR_UTILS_NS::Set<const SRSLFunction*> m_emittedFunctions;
        mutable bool m_forceExplicitTextureLod = false;

        /// Populated during GenerateUniforms(): maps uniform/SSBO/push constant field name → "blockVarName.fieldName"
        /// so that GenerateExpression() can rewrite bare field references.
        mutable SR_UTILS_NS::Map<SR_UTILS_NS::StringView, SR_UTILS_NS::String> m_fieldToQualified;

        /// Имена функций в модуле: перегрузки получают уникальные имена, WGSL перегрузок не поддерживает
        mutable SR_UTILS_NS::Map<const SRSLFunction*, SR_UTILS_NS::String> m_functionNames;

        /// Возвращаемый тип функции, тело которой генерируется сейчас
        mutable SR_UTILS_NS::String m_currentReturnType;

        /// Поля SSBO, которые передаются в atomic*-функции: в WGSL это atomic<T>, доступ только через atomic*-функции
        mutable SR_UTILS_NS::Set<SR_UTILS_NS::String> m_atomicFields;
        /// Генерируется указатель на атомарное поле (первый аргумент atomic*-функции)
        mutable bool m_isAtomicPointer = false;

        /// ++/-- внутри выражения: WGSL допускает их только оператором, значение выносится до оператора
        mutable SR_UTILS_NS::Map<const SRSLExpr*, SR_UTILS_NS::String> m_hoistedIncrements;
        mutable uint32_t m_hoistedIncrementsCount = 0;

        /// Таблица типов (имя переменной -> WGSL тип), нужна для вывода типов в GenerateExpression().
        mutable SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringView, SR_UTILS_NS::String> m_variableTypes;

        /// Возвращаемые типы пользовательских функций (имя -> WGSL тип).
        mutable SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringView, SR_UTILS_NS::String> m_functionReturnTypes;
        mutable SR_UTILS_NS::Vector<SR_UTILS_NS::String> m_samplerParameterNames{&m_scratch};
        mutable SR_UTILS_NS::Set<SR_UTILS_NS::String> m_attachmentSamplerNames;

        /// Имена вспомогательных функций, которые понадобились при генерации кода.
        mutable bool m_inverseHelpers[3]{};
        mutable bool m_matrixCastHelpers[3][3]{};
        mutable bool m_diagonalHelpers[3]{};
    };
} // namespace SR_SRSL_NS

#endif // SR_ENGINE_WGSL_GENERATOR_INTERNAL_H
