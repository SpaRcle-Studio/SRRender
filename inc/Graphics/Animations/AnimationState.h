//
// Created by Monika on 08.05.2023.
//

#ifndef SR_ENGINE_ANIMATIONSTATE_H
#define SR_ENGINE_ANIMATIONSTATE_H

#include <Graphics/Animations/AnimationStateTransition.h>
#include <Graphics/Animations/AnimationClipEvents.h>
#include <Graphics/Animations/AnimationRootMotion.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Utils/Math/Vector2.h>
#include <Utils/Types/RawPointerHolder.h>

namespace SR_ANIMATIONS_NS {
    class AnimationGraph;
    class AnimationClipData;
    class AnimationChannel;
    class AnimationStateMachine;

    /// Состояние стейта в экземпляре графа
    class SR_GRAPHICS_DLL_API AnimationStateRuntime : public SR_UTILS_NS::NonCopyable {
    public:
        using Ptr = SR_UTILS_NS::RawPointerHolder<AnimationStateRuntime>;

    public:
        ~AnimationStateRuntime() override = default;

    public:
        virtual void Reset() { }
        /// Переставляет проигрывание на нормализованное время; до готовности данных применяется отложенно
        virtual void SetNormalizedTime(float_t normalizedTime) { }

        /// Нормализованное время внутри цикла (0..1)
        SR_NODISCARD virtual float_t GetProgress() const noexcept { return 1.f; }
        SR_NODISCARD virtual float_t GetDuration() const noexcept { return 0.f; }
        SR_NODISCARD virtual float_t GetTime() const noexcept { return 0.f; }
        /// false, пока данные стейта грузятся: он стоит в начале, и exit time его переходов не наступает
        SR_NODISCARD virtual bool IsReady() const noexcept { return true; }
        /// Последний Update с позой записал позу стейта
        SR_NODISCARD virtual bool HasPose() const noexcept { return IsReady(); }
        /// false - прогресс останавливается на 1, и exit time наступает по достижении min(exitTime, 1)
        SR_NODISCARD virtual bool IsLooping() const noexcept { return true; }

    };

    /// @abstract @dontScript
    class SR_GRAPHICS_DLL_API AnimationState : public SR_HTYPES_NS::RefObject<AnimationState>, public SR_UTILS_NS::Serializable {
        SR_CLASS()
        using Transitions = SR_UTILS_NS::Vector<AnimationStateTransition::Ptr>;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationState>;

    public:
        AnimationState();
        ~AnimationState() override;

    public:
        SR_NODISCARD AnimationStateMachine* GetMachine() const noexcept { return m_machine; }
        SR_NODISCARD SR_MATH_NS::FVector2 GetEditorPosition() const noexcept { return m_editorPosition; }
        void SetEditorPosition(const SR_MATH_NS::FVector2& pos) noexcept { m_editorPosition = pos; }

        SR_NODISCARD Transitions& GetTransitions() noexcept { return m_transitions; }
        SR_NODISCARD const Transitions& GetTransitions() const noexcept { return m_transitions; }
        SR_NODISCARD bool IsResetOnPlay() const noexcept { return m_resetOnPlay; }
        SR_NODISCARD uint32_t GetStateIndex() const noexcept;

        void RemoveTransition(AnimationStateTransition* pTransition);

        void SetMachine(AnimationStateMachine* pMachine) { m_machine = pMachine; }
        void SetResetOnPlay(bool reset) { m_resetOnPlay = reset; }
        void SetStateName(SR_UTILS_NS::StringAtom name) { m_stateName = name; }

        void OnStateRemoved(uint32_t stateIndex);

        SR_NODISCARD virtual SR_UTILS_NS::StringAtom GetDefaultStateName() const noexcept;
        SR_NODISCARD SR_UTILS_NS::StringAtom GetStateName() const noexcept;

        SR_NODISCARD virtual AnimationStateRuntime::Ptr CreateRuntime() const;
        /// Записывает позу стейта в context.pPose; без позы только продвигает время и логику.
        /// Повторный вызов в том же context.frame время не продвигает
        virtual void Update(UpdateContext& context, AnimationStateRuntime& runtime) const { }
        /// Запускает подготовку данных под скелет экземпляра (фоновый ретаргет) до первого проигрывания
        virtual void Prepare(const UpdateContext& context) const { }
        /// Собственные переходы стейта проверяются только когда он разрешает выход (вложенная машина - по достижении Exit)
        SR_NODISCARD virtual bool CanExit(const AnimationStateRuntime& runtime) const noexcept { return true; }
        /// Собственные переходы ждут только CanExit, их exit time не проверяется
        SR_NODISCARD virtual bool IsExitGated() const noexcept { return false; }
        /// Стейт не проигрывает позу и не участвует в событиях входа и выхода (Entry, Any State, Exit)
        SR_NODISCARD virtual bool IsService() const noexcept { return false; }

        SR_NODISCARD SR_UTILS_NS::StringAtom GetTag() const noexcept { return m_tag; }

        void SetUserData(void* pUserData) { m_userData = pUserData; }
        SR_NODISCARD void* GetUserData() const noexcept { return m_userData; }
        template<typename T> SR_NODISCARD T* GetUserData() const noexcept { return reinterpret_cast<T*>(m_userData); }

    protected:
        void MarkMachineDirty();

    protected:
        /// @property @getter(GetStateName)
        SR_UTILS_NS::StringAtom m_stateName;
        /// @property @tooltip(Метка для проверки из скриптов, например все стейты атаки)
        SR_UTILS_NS::StringAtom m_tag;
        /// @property @group(Editor) @hidden
        SR_MATH_NS::FVector2 m_editorPosition = SR_MATH_NS::FVector2(0.f, 0.f);
        /// @property
        bool m_resetOnPlay = false;
        /// @property @notNull @hidden
        Transitions m_transitions;

        AnimationStateMachine* m_machine = nullptr;
        void* m_userData = nullptr;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationNoneState : public AnimationState {
        SR_CLASS()
        using Super = AnimationState;
    public:

    };

    /// ----------------------------------------------------------------------------------------------------------------

    SR_ENUM_NS_CLASS_T(AnimationStateLoopMode, uint8_t,
        FromClip,
        Loop,
        Once
    );

    class SR_GRAPHICS_DLL_API AnimationClipStateRuntime final : public AnimationStateRuntime {
    public:
        void Reset() override;
        void SetNormalizedTime(float_t normalizedTime) override;

        SR_NODISCARD float_t GetProgress() const noexcept override;
        SR_NODISCARD float_t GetDuration() const noexcept override { return duration; }
        SR_NODISCARD float_t GetTime() const noexcept override { return time; }
        SR_NODISCARD bool IsReady() const noexcept override { return !isWaiting; }
        SR_NODISCARD bool HasPose() const noexcept override { return !isWaiting && !isFailed; }
        SR_NODISCARD bool IsLooping() const noexcept override { return isLooping; }

    public:
        /// индекс кости в позе для каждого канала клипа, SR_UINT16_MAX - кость не найдена
        SR_UTILS_NS::Vector<uint16_t> channelBones;
        SR_UTILS_NS::Vector<uint32_t> channelHints;
        /// индекс значения в позе для каждой кривой свойства клипа, SR_ID_INVALID - свойство не привязано
        SR_UTILS_NS::Vector<uint32_t> curveIndices;
        SR_UTILS_NS::Vector<uint32_t> curveHints;
        AnimationRootMotionBinding rootMotion;
        AnimationSyncTrack syncTrack;
        /// поза, относительно которой клип additive; nullptr - клип не additive
        SR_UTILS_NS::RawPointerHolder<AnimationPose> pAdditiveBase;
        float_t duration = 0.f;
        float_t time = 0.f;
        float_t sampleTime = 0.f;
        /// продвижение времени за последнее обновление: с advanceFrom на advanceDelta без заворачивания.
        /// По нему срабатывают события клипа и считается root motion
        float_t advanceFrom = 0.f;
        float_t advanceDelta = 0.f;
        /// нормализованное время, которое применится после компиляции; < 0 - нет
        float_t pendingNormalizedTime = -1.f;
        float_t cycleOffset = 0.f;
        uint64_t lastFrame = SR_UINT64_MAX;
        uint64_t compiledSlotRevision = SR_UINT64_MAX;
        uint64_t compiledClipRevision = SR_UINT64_MAX;
        uint64_t compiledAdditiveSlotRevision = SR_UINT64_MAX;
        uint64_t compiledAdditiveRevision = SR_UINT64_MAX;
        /// id AnimationBoneHierarchy скелета и rig, под которые построены channelBones: пересборка скелета меняет индексы костей
        uint64_t compiledHierarchyId = SR_UINT64_MAX;
        const SkeletonRig* pCompiledRig = nullptr;
        bool compiled = false;
        /// каналы готовы, но привязать их нельзя (каналов нет или нет скелета): стейт не проиграет клип
        bool isFailed = false;
        /// до первого обновления неизвестно, готовы ли данные: переходы проверяются раньше, чем стейт обновится
        bool isWaiting = true;
        bool isLooping = true;

    };

    class SR_GRAPHICS_DLL_API AnimationClipState : public AnimationState {
        SR_CLASS()
        using Super = AnimationState;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationClipState>;

    public:
        AnimationClipState();
        ~AnimationClipState() override;

        SR_NODISCARD AnimationStateRuntime::Ptr CreateRuntime() const override;
        void Update(UpdateContext& context, AnimationStateRuntime& runtime) const override;
        void Prepare(const UpdateContext& context) const override;

        /// Файловый клип ссылается на тот же файл, встроенный - на те же данные без копии
        void SetClip(const SR_UTILS_NS::AssetSlot& source);
        void SetSpeed(float_t speed) noexcept { m_speed = speed; }
        void SetLoopMode(AnimationStateLoopMode loopMode) noexcept { m_loopMode = loopMode; }

        SR_NODISCARD const SR_UTILS_NS::AssetSlot& GetClipSlot() const noexcept { return m_clip; }
        SR_NODISCARD SR_UTILS_NS::StringAtom GetDefaultStateName() const noexcept override;

    protected:
        /// @property
        SR_UTILS_NS::AssetSlot m_clip;
        /// @property @drag(0.01f) @tooltip(Множитель скорости клипа)
        float_t m_speed = 1.f;
        /// @property @tooltip(Float-параметр, на который дополнительно умножается скорость; пусто - не используется)
        SR_UTILS_NS::StringAtom m_speedParameter;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Нормализованное время, с которого стейт начинает после сброса)
        float_t m_cycleOffset = 0.f;
        /// @property @tooltip(Зацикливание: как в клипе или переопределено стейтом)
        AnimationStateLoopMode m_loopMode = AnimationStateLoopMode::FromClip;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    /// @hidden
    class SR_GRAPHICS_DLL_API AnimationEntryPointState : public AnimationState {
        SR_CLASS()
        using Super = AnimationState;
    public:
        SR_NODISCARD bool IsService() const noexcept override { return true; }

    };

    /// Его переходы проверяются из любого стейта машины, раньше переходов текущего стейта
    /// @hidden
    class SR_GRAPHICS_DLL_API AnimationAnyState : public AnimationState {
        SR_CLASS()
        using Super = AnimationState;
    public:
        SR_NODISCARD bool IsService() const noexcept override { return true; }
        SR_NODISCARD SR_UTILS_NS::StringAtom GetDefaultStateName() const noexcept override;

    };

    /// Переход в Exit завершает вложенную машину (срабатывают переходы её стейта в родительской машине),
    /// корневая машина начинает заново с Entry
    /// @hidden
    class SR_GRAPHICS_DLL_API AnimationExitState : public AnimationState {
        SR_CLASS()
        using Super = AnimationState;
    public:
        SR_NODISCARD bool IsService() const noexcept override { return true; }
        SR_NODISCARD SR_UTILS_NS::StringAtom GetDefaultStateName() const noexcept override;

    };
}

#endif //SR_ENGINE_ANIMATIONSTATE_H
