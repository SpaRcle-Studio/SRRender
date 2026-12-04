//
// Created by Monika on 08.05.2023.
//

#ifndef SR_ENGINE_ANIMATIONSTATE_H
#define SR_ENGINE_ANIMATIONSTATE_H

#include <Graphics/Animations/AnimationStateTransition.h>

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

        SR_NODISCARD virtual float_t GetProgress() const noexcept { return 1.f; }
        SR_NODISCARD virtual float_t GetDuration() const noexcept { return 0.f; }
        SR_NODISCARD virtual float_t GetTime() const noexcept { return 0.f; }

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

        void OnStateRemoved(uint32_t stateIndex);

        SR_NODISCARD virtual SR_UTILS_NS::StringAtom GetDefaultStateName() const noexcept;
        SR_NODISCARD SR_UTILS_NS::StringAtom GetStateName() const noexcept;

        SR_NODISCARD virtual AnimationStateRuntime::Ptr CreateRuntime() const;
        /// Записывает позу стейта в context.pPose. Повторный вызов в том же context.frame не продвигает время
        virtual void Update(UpdateContext& context, AnimationStateRuntime& runtime) const { }
        /// Запускает подготовку данных под скелет экземпляра (фоновый ретаргет) до первого проигрывания
        virtual void Prepare(const UpdateContext& context) const { }

        void SetUserData(void* pUserData) { m_userData = pUserData; }
        SR_NODISCARD void* GetUserData() const noexcept { return m_userData; }
        template<typename T> SR_NODISCARD T* GetUserData() const noexcept { return reinterpret_cast<T*>(m_userData); }

    protected:
        void MarkMachineDirty();

    protected:
        /// @property @getter(GetStateName)
        SR_UTILS_NS::StringAtom m_stateName;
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

    class SR_GRAPHICS_DLL_API AnimationClipStateRuntime final : public AnimationStateRuntime {
    public:
        void Reset() override;

        SR_NODISCARD float_t GetProgress() const noexcept override;
        SR_NODISCARD float_t GetDuration() const noexcept override { return duration; }
        SR_NODISCARD float_t GetTime() const noexcept override { return time; }

    public:
        /// индекс кости в позе для каждого канала клипа, SR_UINT16_MAX - кость не найдена
        SR_UTILS_NS::Vector<uint16_t> channelBones;
        SR_UTILS_NS::Vector<uint32_t> channelHints;
        float_t duration = 0.f;
        float_t time = 0.f;
        float_t sampleTime = 0.f;
        uint64_t lastFrame = SR_UINT64_MAX;
        uint64_t compiledSlotRevision = SR_UINT64_MAX;
        uint64_t compiledClipRevision = SR_UINT64_MAX;
        bool compiled = false;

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

        SR_NODISCARD const SR_UTILS_NS::AssetSlot& GetClipSlot() const noexcept { return m_clip; }
        SR_NODISCARD SR_UTILS_NS::StringAtom GetDefaultStateName() const noexcept override;

    private:
        bool Compile(UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::Vector<AnimationChannel>& channels) const;
        void AdvanceTime(AnimationClipStateRuntime& runtime, const AnimationClipData& clip, float_t dt) const;

    protected:
        /// @property
        SR_UTILS_NS::AssetSlot m_clip;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    /// @hidden
    class SR_GRAPHICS_DLL_API AnimationEntryPointState : public AnimationState {
        SR_CLASS()
        using Super = AnimationState;
    public:

    };
}

#endif //SR_ENGINE_ANIMATIONSTATE_H
