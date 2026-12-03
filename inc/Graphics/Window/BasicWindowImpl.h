//
// Created by Monika on 20.03.2021.
//

#ifndef SR_ENGINE_BASICWINDOW_IMPL_H
#define SR_ENGINE_BASICWINDOW_IMPL_H

#include <Graphics/stdInclude.h>

#include <Utils/Math/Vector3.h>
#include <Utils/Types/Function.h>
#include <Utils/Types/String.h>

#include <Graphics/Pipeline/PipelineType.h>

namespace SR_GRAPH_NS {
    enum class WindowState {
        Default, Collapsed, Maximized, FullScreen
    };

    SR_ENUM_NS_CLASS_T(WindowType, uint8_t, Unknown, Auto, Headless, Android, Win32, X11, Wayland, GLFW, SDL, Emscripten);

    class SR_GRAPHICS_DLL_API BasicWindowImpl : public SR_UTILS_NS::NonCopyable {
    public:
        using Super = SR_UTILS_NS::NonCopyable;
        using ResizeCallback = SR_HTYPES_NS::Function<void(BasicWindowImpl*, int32_t, int32_t)>;
        using MoveCallback = SR_HTYPES_NS::Function<void(BasicWindowImpl*, int32_t, int32_t)>;
        using ScrollCallback = SR_HTYPES_NS::Function<void(BasicWindowImpl*, double_t, double_t)>;
        using FocusCallback = SR_HTYPES_NS::Function<void(BasicWindowImpl*, bool)>;
        using CloseCallback = SR_HTYPES_NS::Function<void(BasicWindowImpl*)>;
        using DrawCallback = SR_HTYPES_NS::Function<void(BasicWindowImpl*)>;
    public:
        explicit BasicWindowImpl()
            : Super()
        { }

        ~BasicWindowImpl() override;

        static BasicWindowImpl* CreatePlatformWindow(WindowType type);

    public:
        void SetResizeCallback(const ResizeCallback& callback);
        void SetMoveCallback(const MoveCallback& callback);
        void SetScrollCallback(const ScrollCallback& callback);
        void SetFocusCallback(const FocusCallback& callback);
        void SetCloseCallback(const CloseCallback& callback);
        void SetDrawCallback(const DrawCallback& callback);

        void SetValid(const bool valid) { m_isValid = valid; }
        void SetClosed(const bool closed) { m_isClosed = closed; }

        SR_NODISCARD virtual WindowType GetType() const = 0;

        SR_NODISCARD virtual WindowState GetState() const { return m_state; }
        SR_NODISCARD virtual uint32_t GetSurfaceWidth()  const { return m_surfaceSize.x; }
        SR_NODISCARD virtual uint32_t GetSurfaceHeight() const { return m_surfaceSize.y; }
        SR_NODISCARD virtual uint32_t GetWidth()  const { return m_size.x; }
        SR_NODISCARD virtual uint32_t GetHeight() const { return m_size.y; }
        SR_NODISCARD virtual bool IsValid() const { return m_isValid; };
        SR_NODISCARD virtual bool IsCollapsed() const { return m_collapsed; };
        SR_NODISCARD virtual bool IsMaximized() const { return m_maximize; };
        SR_NODISCARD virtual bool IsHeaderEnabled() const { return m_headerEnabled; };
        SR_NODISCARD virtual bool IsFocused() const { return m_isFocused; };
        SR_NODISCARD virtual float_t GetScreenDPI() const { return 0.0f; }
        SR_NODISCARD bool IsClosed() const { return m_isClosed; };
        SR_NODISCARD bool IsInitialized() const { return m_isInitialized; };
        SR_NODISCARD virtual SR_MATH_NS::IVector2 GetPosition() const { return SR_MATH_NS::IVector2(); }
        SR_NODISCARD virtual SR_MATH_NS::IVector2 GetScreenResolution() const { return SR_MATH_NS::IVector2(); }
        SR_NODISCARD virtual SR_MATH_NS::IVector2 ClientToScreen(const SR_MATH_NS::IVector2& pos) const { return SR_MATH_NS::IVector2(); }
        SR_NODISCARD virtual SR_MATH_NS::IVector2 ScreenToClient(const SR_MATH_NS::IVector2& pos) const { return SR_MATH_NS::IVector2(); }
        SR_NODISCARD virtual bool IsVisible() const { return true; }
        SR_NODISCARD virtual bool IsSurfaceAvailable() const { return true; }

        SR_NODISCARD const ScrollCallback& GetScrollCallback() const { return m_scrollCallback; }

        virtual void Close() { m_isClosed = true;  m_isValid = false; }

        virtual void Resize(uint32_t width, uint32_t height) { }
        virtual void Move(int32_t x, int32_t y) { }
        virtual void Centralize() { }
        virtual void Collapse() { }
        virtual void Expand() { }
        virtual void Maximize() { }
        virtual void Restore() { }
        virtual void PollEvents() { };
        virtual void SwapBuffers() const { };
        virtual void SetIcon(const SR_UTILS_NS::String& path) { }
        virtual void SetHeaderEnabled(bool enable) { }
        virtual bool IsFullScreen() { return false; }
        virtual void SetFullScreen(bool value) { }

        SR_NODISCARD virtual void* GetHandle() const;

        /// Вызывать только в том потоке, в котором будет использоваться окно
        virtual bool Initialize(const SR_UTILS_NS::String& name,
                const SR_MATH_NS::IVector2& position,
                const SR_MATH_NS::UVector2& size,
                bool fullScreen, bool resizable) = 0;

    protected:
        bool m_headerEnabled = true;
        bool m_collapsed = false;
        bool m_isResizable = false;
        bool m_isFocused = false;
        bool m_maximize = false;
        std::atomic<bool> m_isClosed = false;
        std::atomic<bool> m_isValid = false;
        std::atomic<bool> m_isInitialized = false;

        ResizeCallback m_resizeCallback;
        MoveCallback m_moveCallback;
        ScrollCallback m_scrollCallback;
        FocusCallback m_focusCallback;
        CloseCallback m_closeCallback;
        DrawCallback m_drawCallback;

        WindowState m_state = WindowState::Default;

        SR_MATH_NS::IVector2 m_position;
        SR_MATH_NS::UVector2 m_size;
        SR_MATH_NS::UVector2 m_surfaceSize;

    };
}

#endif //SR_ENGINE_BASICWINDOW_IMPL_H
