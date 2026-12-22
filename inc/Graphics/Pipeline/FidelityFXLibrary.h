//
// Created by Monika on 22.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PIPELINE_FIDELITY_FX_LIBRARY_H
#define SR_ENGINE_GRAPHICS_PIPELINE_FIDELITY_FX_LIBRARY_H

#include <Graphics/stdInclude.h>

#include <Utils/Common/Singleton.h>
#include <Utils/Types/Thread.h>

namespace SR_GRAPH_NS {
    /// Подписанные DLL AMD FSR (ffx-api для Vulkan) не входят в сборку: при первом запросе они скачиваются из
    /// репозитория AMD закреплённой версии, проверяются по SHA-256 и кешируются, лоадер грузится из кеша.
    class FidelityFXLibrary : public SR_UTILS_NS::Singleton<FidelityFXLibrary> {
        SR_REGISTER_SINGLETON(FidelityFXLibrary)
    public:
        enum class State : uint8_t {
            Idle,
            Loading,
            Ready,
            Failed
        };

        /// Функции ffx-api лоадера, типы — в ffx_api.h
        struct Functions {
            void* pCreateContext = nullptr;
            void* pDestroyContext = nullptr;
            void* pConfigure = nullptr;
            void* pQuery = nullptr;
            void* pDispatch = nullptr;
        };

    public:
        /// Сборка с опцией SR_RENDER_USE_FIDELITYFX (Windows, Vulkan)
        SR_NODISCARD static bool IsCompiled() noexcept;

        /// Начинает скачивание и загрузку в фоне, если они ещё не начаты
        void Request();

        SR_NODISCARD State GetState() const noexcept { return m_state.load(std::memory_order_acquire); }
        SR_NODISCARD bool IsReady() const noexcept { return GetState() == State::Ready; }
        SR_NODISCARD const Functions& GetFunctions() const noexcept { return m_functions; }

        /// Истина один раз после смены состояния на Ready или Failed; вызывать из потока рендера
        SR_NODISCARD bool ConsumeLoadFinished();

        /// Апскейлер не работает на этом устройстве (нет контекста или вызова): до перезапуска вместо FSR работает TAA
        void MarkUnsupported(SR_UTILS_NS::StringView reason);

    protected:
        void OnSingletonDestroy() override;

    private:
        bool Load();
        void JoinThread();

    private:
        std::atomic<State> m_state = State::Idle;
        std::atomic<bool> m_loadFinished = false;
        std::atomic<bool> m_cancel = false;
        SR_HTYPES_NS::Thread::Ptr m_pThread = nullptr;
        void* m_pModule = nullptr;
        Functions m_functions;

    };
}

#endif //SR_ENGINE_GRAPHICS_PIPELINE_FIDELITY_FX_LIBRARY_H
