//
// Created by monika on 2/4/26.
//

#ifndef SR_ENGINE_GRAPHICS_WAYLAND_WINDOW_H
#define SR_ENGINE_GRAPHICS_WAYLAND_WINDOW_H

#ifdef SR_COMMON_USE_NATIVE_WAYLAND
    #include <Graphics/Window/BasicWindowImpl.h>

    #include <Utils/Math/Rect.h>
    #include <Utils/Platform/Platform.h>
    #include <Utils/Types/Optional.h>
    #include <Utils/Types/RawPointerHolder.h>
    #include <Utils/Types/String.h>
    #include <Utils/Types/Thread.h>

    #include <linux/input.h>
    #include <wayland-client-core.h>
    #include <wayland-client-protocol.h>
    #include <wayland-client.h>
    #include <wayland-cursor.h>
    #include <wayland-util.h>
    #include <xkbcommon/xkbcommon.h>

extern "C" {
    #include <fractional-scale-v1-client-protocol.h>
    #include <pointer-constraints-unstable-v1.h>
    #include <relative-pointer-unstable-v1.h>
    #include <viewporter-client-protocol.h>
    #include <xdg-decoration-unstable-v1.h>
    #include <xdg-shell-client-protocol.h>
}

namespace SR_GRAPH_NS {
    struct WaylandClipboardState;

    class WaylandWindow : public BasicWindowImpl {
        using Super = BasicWindowImpl;

        /// Масштабы окна хранятся в долях 1/120, как в wp_fractional_scale_v1
        static constexpr int32_t SCALE_UNIT = 120;

    public:
        struct SurfaceBuffer {
            int width = 0, height = 0;
            uint32_t color = 0;
            char* name = nullptr;
            int fd = -1;
            int stride = 0, size = 0;
            int poolCapacity = 0;
            struct wl_shm_pool* pool = nullptr;
            struct wl_buffer* buffer = nullptr;
            uint32_t* pixels = nullptr;
        };
        struct Output {
            uint32_t name = -1;          // id, пришедший из registry
            wl_output* output = nullptr; // сам объект wl_output
            int scale = 0.f;             // текущий scale (wl_output.scale)
            int width = -1;              // физическая ширина монитора
            int height = -1;             // физическая высота
        };

    public:
        explicit WaylandWindow()
            : Super() {}
        ~WaylandWindow() override;

    public:
        bool Initialize(
            const SR_UTILS_NS::String& name, const SR_MATH_NS::IVector2& position, const SR_MATH_NS::UVector2& size,
            bool fullScreen, bool resizable
        ) override;

        SR_NODISCARD WindowType GetType() const override { return WindowType::Wayland; }
        SR_NODISCARD void* GetHandle() const override { return m_surface; }

        uint32_t GetSurfaceWidth() const override { return static_cast<uint32_t>(m_internalWidth); }
        uint32_t GetSurfaceHeight() const override { return static_cast<uint32_t>(m_internalHeight); }
        uint32_t GetWidth() const override { return static_cast<uint32_t>(m_internalWidth); }
        uint32_t GetHeight() const override { return static_cast<uint32_t>(m_internalHeight); }
        SR_NODISCARD float_t GetScreenDPI() const override;
        SR_NODISCARD SR_MATH_NS::IVector2 GetScreenResolution() const override { return GetMaxOutputResolution(); }
        /// Wayland не сообщает положение окна на экране: экранные координаты указателя - это координаты клиента
        SR_NODISCARD SR_MATH_NS::IVector2 ClientToScreen(const SR_MATH_NS::IVector2& pos) const override { return pos; }
        SR_NODISCARD SR_MATH_NS::IVector2 ScreenToClient(const SR_MATH_NS::IVector2& pos) const override { return pos; }
        /// Масштаб буфера: размер поверхности в пикселях = логический размер * масштаб
        SR_NODISCARD float_t GetScale() const { return static_cast<float_t>(m_bufferScale) / static_cast<float_t>(SCALE_UNIT); }

        void PollEvents() override;
        void Close() override;
        void Maximize() override;
        void Restore() override;
        void Collapse() override;
        void SetFullScreen(bool value) override;
        bool IsFullScreen() override { return m_isFullScreen; }

    public:
        /// ========= INTERNAL FUNCTIONS =========

        SR_NODISCARD Output& FindOutput(wl_output* pOutput);

        void SetPendingSize(const SR_MATH_NS::IVector2& size) { m_pendingSize = size; }
        void SetMaximized(bool isMaximized) { m_isMaximized = isMaximized; }
        void SetFullScreenState(bool isFullScreen) { m_isFullScreen = isFullScreen; }

        void SetCompositor(struct wl_compositor* pCompositor) { m_compositor = pCompositor; }
        void SetSubCompositor(struct wl_subcompositor* pSubCompositor) { m_subCompositor = pSubCompositor; }
        void SetDecorationManager(zxdg_decoration_manager_v1* pDecorationManager) {
            m_decorationManager = pDecorationManager;
        }
        void SetDecoration(zxdg_toplevel_decoration_v1* pDecoration) { m_decoration = pDecoration; }
        void SetDisplay(wl_display* pDisplay) { m_display = pDisplay; }
        void SetSeat(wl_seat* pSeat) { m_seat = pSeat; }
        void SetShm(wl_shm* pShm) { m_shm = pShm; }
        void SetDataDeviceManager(wl_data_device_manager* pManager);
        void SetCursorSurface(wl_surface* pCursorSurface) { m_cursorSurface = pCursorSurface; }
        void SetCursorTheme(wl_cursor_theme* pCursorTheme) { m_cursorTheme = pCursorTheme; }
        void SetXdgWMBase(xdg_wm_base* pXdgWMBase) { m_xdgWMBase = pXdgWMBase; }
        void SetDecorationMode(zxdg_toplevel_decoration_v1_mode mode) { m_currentDecorationMode = mode; }
        void SetWaylandConfigured(const bool configured) { m_configured = configured; }
        void SetWaitingForConfigure(const bool waiting) { m_waitingForConfigure = waiting; }
        void SetFractionalScaleManager(wp_fractional_scale_manager_v1* pFractionalScaleManager) {
            m_fractionalScaleManager = pFractionalScaleManager;
        }
        void SetViewporter(wp_viewporter* pViewporter) { m_viewporter = pViewporter; }
        void SetCursorPointer(wl_pointer* pPointer) { m_pointer = pPointer; }
        void SetKeyboard(wl_keyboard* pKeyboard) { m_keyboard = pKeyboard; }
        void SetXkbKeymap(xkb_keymap* pKeymap) { m_pXkbKeymap = pKeymap; }
        void SetXkbState(xkb_state* pState) { m_pXkbState = pState; }
        void SetPointerConstraints(zwp_pointer_constraints_v1* pConstraints) { m_pointerConstraints = pConstraints; }
        void SetRelativePointerManager(zwp_relative_pointer_manager_v1* pManager) {
            m_relativePointerManager = pManager;
        }
        void SetPointerEnterSerial(uint32_t serial) {
            m_pointerEnterSerial = serial;
            m_inputSerial = serial;
        }
        void SetInputSerial(uint32_t serial) { m_inputSerial = serial; }
        void UpdateCursor();
        void SetFocused(bool focused);
        void RequestClose();
        void LockPointer();
        void UnlockPointer();
        void SetPointerSurface(wl_surface* pSurface) { m_pointerSurface = pSurface; }
        void SetPointerPosition(float_t x, float_t y) { m_pointerPosition = {x, y}; }
        bool HandleDecorationButton(uint32_t serial);

        SR_NODISCARD wl_cursor_theme* GetCursorTheme() const { return m_cursorTheme; }
        SR_NODISCARD wl_surface* GetCursorSurface() const { return m_cursorSurface; }
        SR_NODISCARD wl_display* GetDisplay() const { return m_display; }
        SR_NODISCARD wl_seat* GetSeat() const { return m_seat; }
        SR_NODISCARD wl_shm* GetShm() const { return m_shm; }
        SR_NODISCARD xdg_wm_base* GetXdgWMBase() const { return m_xdgWMBase; }
        SR_NODISCARD wl_compositor* GetCompositor() const { return m_compositor; }
        SR_NODISCARD wl_subcompositor* GetSubCompositor() const { return m_subCompositor; }
        SR_NODISCARD zxdg_decoration_manager_v1* GetDecorationManager() const { return m_decorationManager; }
        SR_NODISCARD zxdg_toplevel_decoration_v1* GetDecoration() const { return m_decoration; }
        SR_NODISCARD wl_surface* GetSurface() const { return m_surface; }
        SR_NODISCARD wl_surface* GetClientSurface() const { return m_clientSurface; }
        /// Поверхность, которой владеет свопчейн Vulkan: к ней нельзя прикреплять shm-буферы
        SR_NODISCARD wl_surface* GetRenderSurface() const { return m_useClientDecorations ? m_clientSurface : m_surface; }
        SR_NODISCARD bool IsUseClientDecorations() const { return m_useClientDecorations; }
        SR_NODISCARD bool IsMaximized() const { return m_isMaximized; }
        SR_NODISCARD int GetCompositeWidth() const { return m_compositeWidth; }
        SR_NODISCARD int GetCompositeHeight() const { return m_compositeHeight; }
        SR_NODISCARD SurfaceBuffer& GetSurfaceBuffer() { return m_surfaceBuffer; }
        SR_NODISCARD SurfaceBuffer& GetClientSurfaceBuffer() { return m_clientSurfaceBuffer; }
        SR_NODISCARD bool HasFractionalScale() const { return m_fractionalScale != nullptr; }
        SR_NODISCARD xkb_context* GetXkbContext() const { return m_xkbContext; }
        SR_NODISCARD xkb_keymap* GetXkbKeymap() const { return m_pXkbKeymap; }
        SR_NODISCARD xkb_state* GetXkbState() const { return m_pXkbState; }
        SR_NODISCARD wl_pointer* GetPointer() const { return m_pointer; }
        SR_NODISCARD wl_keyboard* GetKeyboard() const { return m_keyboard; }
        SR_NODISCARD zwp_pointer_constraints_v1* GetPointerConstraints() const { return m_pointerConstraints; }
        SR_NODISCARD zwp_relative_pointer_manager_v1* GetRelativePointerManager() const {
            return m_relativePointerManager;
        }
        SR_NODISCARD uint32_t GetPointerEnterSerial() const { return m_pointerEnterSerial; }
        SR_NODISCARD bool IsCursorLocked() const { return m_cursorLocked; }
        /// Логическая позиция указателя на текущей поверхности -> пиксели буфера области рендера
        SR_NODISCARD SR_MATH_NS::FVector2 PointerToClientPosition(const SR_MATH_NS::FVector2& position) const;

        SR_MATH_NS::IVector2 GetMaxOutputResolution() const;

        /// Логический размер области рендера, без рамки CSD
        void InternalSetWindowSize(int logicalWidth, int logicalHeight);
        void SetFractionalScale(int32_t scale) { m_fractionalScaleValue = scale; }
        bool ResizeSurfaceBuffer(SurfaceBuffer* pBuffer, wl_surface* pSurface);
        void AddOutput(Output output) { m_outputs.emplace_back(output); }
        void RemoveOutput(uint32_t name);
        void AddEnteredOutput(wl_output* pOutput) { m_enteredOutputs.insert(pOutput); }
        void RemoveEnteredOutput(wl_output* pOutput) { m_enteredOutputs.erase(pOutput); }
        void RecalculateScale();

    private:
        bool DoWaylandPollEvents();
        void ThreadFunction();
        SR_NODISCARD int32_t ToBufferSize(int32_t logicalSize) const;
        void ApplySurfaceScale(wl_surface* pSurface, wp_viewport* pViewport, int32_t logicalWidth, int32_t logicalHeight);
        void RegisterPlatformCallbacks();
        void SetCursorVisibleNative(bool isVisible);
        void ShowWindowNative(void* pHandle, SR_PLATFORM_NS::ShowWindowActionType action);
        void TextToClipboardNative(const SR_UTILS_NS::String& text);
        SR_UTILS_NS::String GetClipboardTextNative();
        void ClearClipboardNative();
        void CopyFilesToClipboardNative(const SR_UTILS_NS::Vector<SR_UTILS_NS::Path>& paths);
        void PasteFilesFromClipboardNative(const SR_UTILS_NS::Path& destination);
        SR_UTILS_NS::String ReadClipboardData(SR_UTILS_NS::StringView mimeType);
        void SetClipboardData(const SR_UTILS_NS::String& text, const SR_UTILS_NS::String& uriList);
        void DestroyClipboardSource();
        void DestroyNativeResources();
        SR_UTILS_NS::Vector<SR_MATH_NS::UVector2> GetScreenResolutionsNative() const;

    private:
        SR_UTILS_NS::Optional<SR_MATH_NS::IVector2> m_pendingSize;
        SR_MATH_NS::IVector2 m_lastSize;

        int m_internalWidth = 0;
        int m_internalHeight = 0;
        int m_compositeWidth = 0;
        int m_compositeHeight = 0;
        bool m_useClientDecorations = false;
        bool m_isMaximized = false;
        std::atomic<bool> m_isFullScreen = false;

        std::atomic<bool> m_waitingForConfigure = false;
        std::atomic<bool> m_configured = false;

        SR_HTYPES_NS::Thread::Ptr m_thread = nullptr;

        SR_MATH_NS::IRect m_clientRectDragTopBar;

        SR_MATH_NS::IRect m_clientRectResizeLeftBar;
        SR_MATH_NS::IRect m_clientRectResizeRightBar;
        SR_MATH_NS::IRect m_clientRectResizeBottomBar;
        SR_MATH_NS::IRect m_clientRectResizeTopBar;

        SR_MATH_NS::IRect m_clientRectResizeTopLeft;
        SR_MATH_NS::IRect m_clientRectResizeTopRight;
        SR_MATH_NS::IRect m_clientRectResizeBottomLeft;
        SR_MATH_NS::IRect m_clientRectResizeBottomRight;

        SR_MATH_NS::IRect m_clientRectButtonClose;
        SR_MATH_NS::IRect m_clientRectButtonMax;
        SR_MATH_NS::IRect m_clientRectButtonMin;

        SurfaceBuffer m_surfaceBuffer;
        SurfaceBuffer m_clientSurfaceBuffer;
        SR_UTILS_NS::RawPointerHolder<WaylandClipboardState> m_clipboard;
        zxdg_toplevel_decoration_v1_mode m_currentDecorationMode = ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE;

        wl_keyboard* m_keyboard = nullptr;
        wl_pointer* m_pointer = nullptr;
        wl_surface* m_pointerSurface = nullptr;
        SR_MATH_NS::FVector2 m_pointerPosition = {};
        wl_surface* m_surface = nullptr;
        wl_surface* m_clientSurface = nullptr;
        wl_subsurface* m_clientSubSurface = nullptr;
        wl_display* m_display = nullptr;
        wl_compositor* m_compositor = nullptr;
        wl_subcompositor* m_subCompositor = nullptr;
        wl_seat* m_seat = nullptr;
        wl_shm* m_shm = nullptr;
        wl_surface* m_cursorSurface = nullptr;
        wl_cursor_theme* m_cursorTheme = nullptr;
        wl_registry* m_registry = nullptr;
        wp_fractional_scale_manager_v1* m_fractionalScaleManager = nullptr;
        wp_fractional_scale_v1* m_fractionalScale = nullptr;
        wp_viewporter* m_viewporter = nullptr;
        wp_viewport* m_viewport = nullptr;
        wp_viewport* m_clientViewport = nullptr;

        xkb_context* m_xkbContext = nullptr;
        xkb_keymap* m_pXkbKeymap = nullptr; xkb_state* m_pXkbState = nullptr;

        SR_UTILS_NS::Vector<Output> m_outputs;
        SR_UTILS_NS::Set<wl_output*> m_enteredOutputs;
        int32_t m_scale = SCALE_UNIT;
        int32_t m_bufferScale = SCALE_UNIT;
        /// 0 - композитор не присылал
        int32_t m_fractionalScaleValue = 0;
        int32_t m_cursorScale = 0;

        xdg_surface* m_xdgSurface = nullptr;
        xdg_toplevel* m_xdgToplevel = nullptr;
        xdg_wm_base* m_xdgWMBase = nullptr;

        zxdg_decoration_manager_v1* m_decorationManager = nullptr;
        zxdg_toplevel_decoration_v1* m_decoration = nullptr;

        zwp_pointer_constraints_v1* m_pointerConstraints = nullptr;
        zwp_relative_pointer_manager_v1* m_relativePointerManager = nullptr;
        zwp_locked_pointer_v1* m_lockedPointer = nullptr;
        zwp_relative_pointer_v1* m_relativePointer = nullptr;
        uint32_t m_pointerEnterSerial = 0;
        uint32_t m_inputSerial = 0;
        bool m_cursorLocked = false;
        bool m_cursorVisible = true;
    };
} // namespace SR_GRAPH_NS

#endif

#endif // SR_ENGINE_GRAPHICS_WAYLAND_WINDOW_H
