//
// Created by innerviewer on 06/11/23.
//

#ifndef SR_ENGINE_X11WINDOW_H
#define SR_ENGINE_X11WINDOW_H

#include <Graphics/Window/BasicWindowImpl.h>

#include <xcb/xcb.h>

namespace SR_GRAPH_NS {
/*    class X11Window : public BasicWindowImpl {
        using Super = BasicWindowImpl;
    public:
        explicit X11Window()
                : Super()
        { }

    public:
        bool Initialize(const SR_UTILS_NS::String& name,
                        const SR_MATH_NS::IVector2& position,
                        const SR_MATH_NS::UVector2& size,
                        bool fullScreen, bool resizable) override;

        SR_NODISCARD WindowType GetType() const override { return WindowType::X11; }
    public:
        void PollEvents() override;

        xcb_intern_atom_reply_t* ChangeWMProperty(const SR_UTILS_NS::String& atomName);
        xcb_intern_atom_reply_t* ChangeAtom(const SR_UTILS_NS::String& propertyName, const SR_UTILS_NS::String& atomName);
        SR_UTILS_NS::Vector<xcb_intern_atom_reply_t*> ChangeAtoms(const SR_UTILS_NS::String& propertyName, const SR_UTILS_NS::Vector<SR_UTILS_NS::String>& atomNames);

        void Close() override;
        //void Maximize() override;
        //void Restore() override;
        //void Collapse() override;
        //void Expand() override;
        //void Centralize() override;

        SR_NODISCARD void* GetHandle() const override;
        SR_NODISCARD xcb_connection_t* GetConnection() const;
        SR_NODISCARD uint32_t GetWindow() const;
        SR_NODISCARD void* GetDisplay() const;
        SR_NODISCARD SR_MATH_NS::IVector2 GetScreenResolution() const override;

        void SetResizable(bool resizable) const;
        void SetFullscreen(bool fullscreen) const;
        //void SetHeaderEnabled(bool enable) override;
        //void SetIcon(const SR_UTILS_NS::String& path) override;
        //void Move(int32_t x, int32_t y) override;
        //void Resize(uint32_t w, uint32_t h) override;
    private:
        void PollEventsHandler();

    private:
        void* m_display = nullptr;
        uint32_t m_window = 0;
        xcb_connection_t* m_connection = nullptr;

        xcb_intern_atom_reply_t* m_deleteWindowReply = nullptr;
        xcb_intern_atom_reply_t* m_wmProtocols = nullptr;
    };*/
}

#endif //SR_ENGINE_X11WINDOW_H
