//
// Created by Nikita on 26.03.2021.
//

#ifndef SR_ENGINE_WIN32WINDOW_H
#define SR_ENGINE_WIN32WINDOW_H

#include <Graphics/Window/BasicWindowImpl.h>
#include <Utils/Types/Optional.h>

/// TODO: move to platform class
#include <Windows.h>

namespace SR_GRAPH_NS::WinAPI {
    enum class StyleState {
        Wait, Changing, Changed
    };
}

namespace SR_GRAPH_NS {
    class Win32Window : public BasicWindowImpl {
        using Super = BasicWindowImpl;
    public:
        explicit Win32Window()
            : Super()
            , m_styleState(WinAPI::StyleState::Changed)
        { }

    public:
        bool Initialize(const SR_UTILS_NS::String& name,
                        const SR_MATH_NS::IVector2& position,
                        const SR_MATH_NS::UVector2& size,
                        bool fullScreen, bool resizable) override;

        SR_NODISCARD SR_MATH_NS::IVector2 GetPosition() const override;
        SR_NODISCARD SR_FORCE_INLINE HINSTANCE GetHINSTANCE() const { return m_hInst; }
        SR_NODISCARD SR_FORCE_INLINE HWND GetHWND() const { return m_hWnd; }
        SR_NODISCARD SR_MATH_NS::IVector2 GetScreenResolution() const override;
        SR_NODISCARD void* GetHandle() const override;
        SR_NODISCARD float_t GetScreenDPI() const override;

        SR_NODISCARD SR_MATH_NS::IVector2 ClientToScreen(const SR_MATH_NS::IVector2& pos) const override;
        SR_NODISCARD SR_MATH_NS::IVector2 ScreenToClient(const SR_MATH_NS::IVector2& pos) const override;

        SR_NODISCARD WindowType GetType() const override { return WindowType::Win32; }
        SR_NODISCARD bool IsVisible() const override;

        void SwapBuffers() const override;
        void PollEvents() override;

        void Close() override;
        void Maximize() override;
        void Restore() override;
        void Collapse() override;
        void Expand() override;
        void Centralize() override;

        void SetHeaderEnabled(bool enable) override;
        void SetIcon(const SR_UTILS_NS::String& path) override;
        void Move(int32_t x, int32_t y) override;
        void Resize(uint32_t w, uint32_t h) override;
        bool IsFullScreen() override { return m_fullscreen.load(); }
        void SetFullScreen(bool value) override;

    private:
        LRESULT CALLBACK ReadWmdProcedure(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
        static LRESULT CALLBACK WndProcedure(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

        SR_NODISCARD uint32_t GetWindowDPI() const;
        SR_NODISCARD int32_t ScaleByDPI(int32_t value) const;
        /// Отступы неклиентской области для текущего стиля: left и top отрицательные.
        SR_NODISCARD RECT CalculateFrameInsets() const;
        SR_NODISCARD RECT CalculateMaximizedClientRect() const;

    private:
        std::atomic<WinAPI::StyleState> m_styleState;
        std::atomic<bool> m_fullscreen = false;
        WINDOWPLACEMENT m_windowedPlacement = { sizeof(WINDOWPLACEMENT) };
        LONG_PTR m_windowedStyle = 0;
        bool m_windowedHeaderEnabled = true;

        SR_UTILS_NS::Vector<void*> m_viewports;
        SR_MATH_NS::IVector2 m_position;
        mutable SR_UTILS_NS::Optional<float_t> m_screenDPI;

        HWND      m_hWnd       = nullptr;
        HDC       m_hDC        = nullptr;
        HGLRC     m_hRC        = nullptr;
        HINSTANCE m_hInst      = nullptr;
        DWORD     m_dwExStyle  = 0;
        DWORD     m_dwStyle    = 0;

    };
}

#endif //SR_ENGINE_WIN32WINDOW_H
