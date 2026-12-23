//
// Created by monika on 2/4/26.
//

#ifdef SR_COMMON_USE_NATIVE_WAYLAND

    #include <Graphics/Window/WaylandWindow.h>

    #include <Utils/Input/InputSystem.h>
    #include <Utils/Input/KeyCodes.h>
    #include <Utils/Platform/Platform.h>
    #include <Utils/Profile/TracyContext.h>

    #include <fcntl.h>
    #include <poll.h>
    #include <sys/mman.h>

    #define DECORATIONS_BAR_SIZE 8
    #define DECORATIONS_TOPBAR_SIZE 32
    #define DECORATIONS_BUTTON_SIZE 32

namespace SR_GRAPH_NS {
    struct ClipboardOffer {
        wl_data_offer* pOffer = nullptr;
        SR_UTILS_NS::Vector<SR_UTILS_NS::String> mimeTypes;
    };

    struct WaylandClipboardState {
        wl_data_device_manager* pManager = nullptr;
        wl_data_device* pDevice = nullptr;
        wl_data_source* pSource = nullptr;
        SR_UTILS_NS::RawPointerHolder<ClipboardOffer> pPendingOffer;
        SR_UTILS_NS::RawPointerHolder<ClipboardOffer> pSelectionOffer;
        SR_UTILS_NS::String text;
        SR_UTILS_NS::String uriList;
        bool ownsSelection = false;
    };

    namespace Details {
        SR_UTILS_NS::StringView GetErrnoDescription(int error) {
            switch (error) {
                case EACCES:       return "EACCES: Permission denied";
                case EEXIST:       return "EEXIST: File exists";
                case EINVAL:       return "EINVAL: Invalid argument";
                case EMFILE:       return "EMFILE: Too many open files";
                case ENFILE:       return "ENFILE: File table overflow";
                case ENOENT:       return "ENOENT: No such file or directory";
                case ENOSPC:       return "ENOSPC: No space left on device";
                case EPERM:        return "EPERM: Operation not permitted";
                case EROFS:        return "EROFS: Read-only file system";
                case ETXTBSY:      return "ETXTBSY: Text file busy";
                case ENOMEM:       return "ENOMEM: Out of memory";
                case EFBIG:        return "EFBIG: File too large";
                case EIO:          return "EIO: I/O error";
                case EPIPE:        return "EPIPE: Broken pipe";
                case EINTR:        return "EINTR: Interrupted system call";
                case EAGAIN:       return "EAGAIN: Resource temporarily unavailable";
                case ENOSYS:       return "ENOSYS: Function not implemented";
                case EBADF:        return "EBADF: Bad file descriptor";
                case EDEADLK:      return "EDEADLK: Resource deadlock would occur";
                case ENAMETOOLONG: return "ENAMETOOLONG: File name too long";
                case ENOLCK:       return "ENOLCK: No record locks available";
                case ENOTEMPTY:    return "ENOTEMPTY: Directory not empty";
                case ELOOP:        return "ELOOP: Too many symbolic links encountered";
                case ENOMSG:       return "ENOMSG: No message of desired type";
                case EIDRM:        return "EIDRM: Identifier removed";
                case ECHRNG:       return "ECHRNG: Channel number out of range";
                case EL2NSYNC:     return "EL2NSYNC: Level 2 not synchronized";
                case EL3HLT:       return "EL3HLT: Level 3 halted";
                case EL3RST:       return "EL3RST: Level 3 reset";
                case ELNRNG:       return "ELNRNG: Link number out of range";
                case EUNATCH:      return "EUNATCH: Protocol driver not attached";
                case ENOCSI:       return "ENOCSI: No CSI structure available";
                case EL2HLT:       return "EL2HLT: Level 2 halted";
                case EBADE:        return "EBADE: Invalid exchange";
                case EBADR:        return "EBADR: Invalid request descriptor";
                case EXFULL:       return "EXFULL: Exchange full";
                case ENOANO:       return "ENOANO: No anode";
                case EBADRQC:      return "EBADRQC: Invalid request code";
                case EBADSLT:      return "EBADSLT: Invalid slot";
                case EBFONT:       return "EBFONT: Bad font file format";
                case ENOSTR:       return "ENOSTR: Device not a stream";
                case ENODATA:      return "ENODATA: No data available";
                case ETIME:        return "ETIME: Timer expired";
                case ENOSR:        return "ENOSR: Out of streams resources";
                case ENONET:       return "ENONET: Machine is not on the network";
                case ENOPKG:       return "ENOPKG: Package not installed";
                case EREMOTE:      return "EREMOTE: Object is remote";
                case ENOLINK:      return "ENOLINK: Link has been severed";
                case EADV:         return "EADV: Advertise error";
                case ESRMNT:       return "ESRMNT: Srmount error";
                case ECOMM:        return "ECOMM: Communication error on send";
                case EPROTO:       return "EPROTO: Protocol error";
                case EMULTIHOP:    return "EMULTIHOP: Multihop attempted";
                case EDOTDOT:      return "EDOTDOT: RFS specific error";
                case EBADMSG:      return "EBADMSG: Not a data message";
                case EOVERFLOW:    return "EOVERFLOW: Value too large for defined data type";
                case ENOTUNIQ:     return "ENOTUNIQ: Name not unique on network";
                case EBADFD:       return "EBADFD: File descriptor in bad state";
                case EREMCHG:      return "EREMCHG: Remote address changed";
                default:           return "Unknown error";
            }
        }

        uint32_t ToColor(char r, char g, char b, char a) {
            uint32_t result = 0;
            char* c = (char*)&result;
            c[0] = b;
            c[1] = g;
            c[2] = r;
            c[3] = a;
            return result;
        }

        void DestroyOffer(SR_UTILS_NS::RawPointerHolder<ClipboardOffer>& offer) {
            if (offer && offer->pOffer) {
                wl_data_offer_destroy(offer->pOffer);
            }
            offer.Reset();
        }

        bool OfferSupports(const ClipboardOffer* pOffer, SR_UTILS_NS::StringView mimeType) {
            if (!pOffer) {
                return false;
            }
            for (auto&& candidate : pOffer->mimeTypes) {
                if (candidate == mimeType) {
                    return true;
                }
            }
            return false;
        }

        void DataSourceSend(void* pData, wl_data_source*, const char* pMimeType, int32_t fd) {
            auto&& pState = static_cast<WaylandClipboardState*>(pData);
            const bool isUriList = SR_UTILS_NS::StringView(pMimeType) == "text/uri-list";
            auto&& data = isUriList ? pState->uriList : pState->text;

            const int32_t flags = fcntl(fd, F_GETFL, 0);
            if (flags >= 0) {
                fcntl(fd, F_SETFL, flags | O_NONBLOCK);
            }

            size_t offset = 0;
            while (offset < data.size()) {
                const ssize_t written = write(fd, data.data() + offset, data.size() - offset);
                if (written > 0) {
                    offset += static_cast<size_t>(written);
                    continue;
                }
                if (written < 0 && errno == EINTR) {
                    continue;
                }
                if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                    pollfd descriptor = {.fd = fd, .events = POLLOUT, .revents = 0};
                    if (poll(&descriptor, 1, 100) > 0 && (descriptor.revents & POLLOUT)) {
                        continue;
                    }
                }
                if (written <= 0) {
                    SR_WARN("WaylandWindow::DataSourceSend() : clipboard transfer interrupted. Error: {}", GetErrnoDescription(errno));
                    break;
                }
            }
            close(fd);
        }

        void DataSourceCancelled(void* pData, wl_data_source* pSource) {
            auto&& pState = static_cast<WaylandClipboardState*>(pData);
            if (pState->pSource == pSource) {
                wl_data_source_destroy(pSource);
                pState->pSource = nullptr;
                pState->ownsSelection = false;
            }
        }

        void DataSourceTarget(void*, wl_data_source*, const char*) { }
        void DataSourceDropPerformed(void*, wl_data_source*) { }
        void DataSourceFinished(void*, wl_data_source*) { }
        void DataSourceAction(void*, wl_data_source*, uint32_t) { }

        static const wl_data_source_listener dataSourceListener = {
            .target = DataSourceTarget,
            .send = DataSourceSend,
            .cancelled = DataSourceCancelled,
            .dnd_drop_performed = DataSourceDropPerformed,
            .dnd_finished = DataSourceFinished,
            .action = DataSourceAction
        };

        void DataOfferOffer(void* pData, wl_data_offer*, const char* pMimeType) {
            if (pMimeType) {
                static_cast<ClipboardOffer*>(pData)->mimeTypes.emplace_back(pMimeType);
            }
        }

        static const wl_data_offer_listener dataOfferListener = {.offer = DataOfferOffer};

        void DataDeviceDataOffer(void* pData, wl_data_device*, wl_data_offer* pOffer) {
            auto&& pState = static_cast<WaylandClipboardState*>(pData);
            DestroyOffer(pState->pPendingOffer);
            pState->pPendingOffer = new ClipboardOffer();
            pState->pPendingOffer->pOffer = pOffer;
            wl_data_offer_add_listener(pOffer, &dataOfferListener, pState->pPendingOffer.Get());
        }

        void DataDeviceSelection(void* pData, wl_data_device*, wl_data_offer* pOffer) {
            auto&& pState = static_cast<WaylandClipboardState*>(pData);
            DestroyOffer(pState->pSelectionOffer);

            if (pOffer && pState->pPendingOffer && pState->pPendingOffer->pOffer == pOffer) {
                pState->pSelectionOffer = std::move(pState->pPendingOffer);
            }
            else {
                DestroyOffer(pState->pPendingOffer);
            }
        }

        void DataDeviceEnter(void*, wl_data_device*, uint32_t, wl_surface*, wl_fixed_t, wl_fixed_t, wl_data_offer*) { }
        void DataDeviceMotion(void*, wl_data_device*, uint32_t, wl_fixed_t, wl_fixed_t) { }
        void DataDeviceDrop(void*, wl_data_device*) { }

        void DataDeviceLeave(void* pData, wl_data_device*) {
            auto&& pState = static_cast<WaylandClipboardState*>(pData);
            DestroyOffer(pState->pPendingOffer);
        }

        static const wl_data_device_listener dataDeviceListener = {
            .data_offer = DataDeviceDataOffer,
            .enter = DataDeviceEnter,
            .leave = DataDeviceLeave,
            .motion = DataDeviceMotion,
            .drop = DataDeviceDrop,
            .selection = DataDeviceSelection
        };

        int32_t HexDigit(char symbol) {
            if (symbol >= '0' && symbol <= '9') {
                return symbol - '0';
            }
            if (symbol >= 'a' && symbol <= 'f') {
                return symbol - 'a' + 10;
            }
            if (symbol >= 'A' && symbol <= 'F') {
                return symbol - 'A' + 10;
            }
            return -1;
        }

        SR_UTILS_NS::String EncodeFileUri(const SR_UTILS_NS::Path& path) {
            char* pAbsolute = realpath(path.c_str(), nullptr);
            if (!pAbsolute) {
                SR_ERROR("WaylandWindow::EncodeFileUri() : failed to resolve path: {}", path);
                return {};
            }

            const SR_UTILS_NS::String absolute(pAbsolute);
            free(pAbsolute);

            SR_UTILS_NS::String result("file://");
            constexpr char hex[] = "0123456789ABCDEF";
            for (const unsigned char symbol : absolute) {
                const bool alphaNumeric = (symbol >= 'a' && symbol <= 'z') || (symbol >= 'A' && symbol <= 'Z') ||
                    (symbol >= '0' && symbol <= '9');
                if (alphaNumeric || symbol == '/' || symbol == '-' || symbol == '_' || symbol == '.' || symbol == '~') {
                    result += static_cast<char>(symbol);
                }
                else {
                    result += '%';
                    result += hex[symbol >> 4];
                    result += hex[symbol & 15];
                }
            }
            return result;
        }

        SR_UTILS_NS::Vector<SR_UTILS_NS::Path> DecodeUriList(const SR_UTILS_NS::String& data) {
            SR_UTILS_NS::Vector<SR_UTILS_NS::Path> paths;
            size_t lineStart = 0;
            while (lineStart < data.size()) {
                size_t lineEnd = lineStart;
                while (lineEnd < data.size() && data[lineEnd] != '\n') {
                    ++lineEnd;
                }

                size_t length = lineEnd - lineStart;
                if (length > 0 && data[lineStart + length - 1] == '\r') {
                    --length;
                }

                SR_UTILS_NS::StringView uri(data.data() + lineStart, length);
                lineStart = lineEnd + 1;
                if (uri.empty() || uri[0] == '#' || !uri.starts_with("file://")) {
                    continue;
                }

                uri = SR_UTILS_NS::StringView(uri.data() + 7, uri.size() - 7);
                if (uri.starts_with("localhost/")) {
                    uri = SR_UTILS_NS::StringView(uri.data() + 9, uri.size() - 9);
                }
                if (uri.empty() || uri[0] != '/') {
                    continue;
                }

                SR_UTILS_NS::String decoded;
                bool valid = true;
                for (size_t i = 0; i < uri.size(); ++i) {
                    if (uri[i] == '%') {
                        if (i + 2 >= uri.size()) {
                            valid = false;
                            break;
                        }
                        const int32_t high = HexDigit(uri[i + 1]);
                        const int32_t low = HexDigit(uri[i + 2]);
                        if (high < 0 || low < 0) {
                            valid = false;
                            break;
                        }
                        const char symbol = static_cast<char>((high << 4) | low);
                        if (symbol == '\0') {
                            valid = false;
                            break;
                        }
                        decoded += symbol;
                        i += 2;
                    }
                    else {
                        decoded += uri[i];
                    }
                }

                if (valid && !decoded.empty()) {
                    paths.emplace_back(decoded);
                }
            }
            return paths;
        }

        void
        registry_add_object(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version);
        void registry_remove_object(void* data, wl_registry* registry, uint32_t name);
        wl_registry_listener registry_listener = {&registry_add_object, &registry_remove_object};

        void seat_capabilities(void* data, wl_seat* seat, uint32_t capabilities);
        wl_seat_listener seat_listener = {&seat_capabilities};

        void xdg_wm_base_ping(void* data, struct xdg_wm_base* base, uint32_t serial);
        xdg_wm_base_listener xdg_wm_base_listener = {.ping = xdg_wm_base_ping};

        void xdg_surface_handle_configure(void* data, xdg_surface* xdg_surface, uint32_t serial);
        xdg_surface_listener xdg_surface_listener = {.configure = xdg_surface_handle_configure};

        void xdg_toplevelconfigure_bounds(void* data, xdg_toplevel* xdg_toplevel, int32_t width, int32_t height);
        void xdg_toplevel_handle_configure(
            void* data, xdg_toplevel* xdg_toplevel, int32_t width, int32_t height, struct wl_array* states
        );
        void xdg_toplevel_handle_close(void* data, xdg_toplevel* xdg_toplevel);
        xdg_toplevel_listener xdg_toplevel_listener = {
            .configure = xdg_toplevel_handle_configure,
            .close = xdg_toplevel_handle_close,
            .configure_bounds = xdg_toplevelconfigure_bounds
        };

        void pointer_enter(
            void* data, wl_pointer* pointer, uint32_t serial, wl_surface* surface, wl_fixed_t surface_x,
            wl_fixed_t surface_y
        );
        void pointer_leave(void* data, wl_pointer* pointer, uint32_t serial, wl_surface* surface);
        void pointer_motion(void* data, wl_pointer* pointer, uint32_t time, wl_fixed_t x, wl_fixed_t y);
        void pointer_button(
            void* data, wl_pointer* pointer, uint32_t serial, uint32_t time, uint32_t button, uint32_t state
        );
        void pointer_axis(void* data, wl_pointer* pointer, uint32_t time, uint32_t axis, wl_fixed_t value);
        wl_pointer_listener pointer_listener = {
            &pointer_enter, &pointer_leave, &pointer_motion, &pointer_button, &pointer_axis
        };

        void output_scale(void* pData, wl_output* pOutput, const int32_t scale) {
            SR_LOG("output_scale() : found output {}, set scale to {}", static_cast<void*>(pOutput), scale);
            static_cast<WaylandWindow*>(pData)->FindOutput(pOutput).scale = scale;
        }

        static void output_geometry(
            void*, wl_output*, int32_t, int32_t, int32_t, int32_t, int32_t, const char*, const char*, int32_t
        ) {}
        static void output_mode(void* pData, wl_output* pOutput, uint32_t flags, int32_t width, int32_t height, int32_t) {
            if (flags & WL_OUTPUT_MODE_CURRENT) {
                auto&& out = static_cast<WaylandWindow*>(pData)->FindOutput(pOutput);
                out.width = width;
                out.height = height;
                SR_LOG("output_mode() : output {} mode set to {}x{}", static_cast<void*>(pOutput), width, height);
            }
        }
        static void output_done(void*, wl_output*) {}

        static const wl_output_listener output_listener = {
            .geometry = output_geometry, .mode = output_mode, .done = output_done, .scale = output_scale
        };

        void keyboard_keymap(void* pData, wl_keyboard*, uint32_t format, int fd, uint32_t size) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);

            if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
                close(fd);
                return;
            }

            /// wl_seat v7+ требует MAP_PRIVATE, для старых версий он тоже корректен
            char* map = (char*)mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
            if (map == MAP_FAILED) {
                SR_ERROR("keyboard_keymap() : failed to map keymap! Error: {}", Details::GetErrnoDescription(errno));
                close(fd);
                return;
            }

            xkb_keymap* pXkbKeymap = pWindow->GetXkbContext() ? xkb_keymap_new_from_string(
                pWindow->GetXkbContext(), map, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS
            ) : nullptr;

            munmap(map, size);
            close(fd);

            if (!pXkbKeymap) {
                SR_ERROR("keyboard_keymap() : failed to compile keymap!");
                return;
            }

            /// keymap может прийти повторно (смена раскладки/устройства)
            if (pWindow->GetXkbState()) {
                xkb_state_unref(pWindow->GetXkbState());
            }
            if (pWindow->GetXkbKeymap()) {
                xkb_keymap_unref(pWindow->GetXkbKeymap());
            }

            pWindow->SetXkbKeymap(pXkbKeymap);
            pWindow->SetXkbState(xkb_state_new(pXkbKeymap));
        }

        void keyboard_modifiers(
            void* pData, wl_keyboard*, uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked,
            uint32_t group
        ) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);

            if (!pWindow->GetXkbState()) {
                return;
            }

            xkb_state_update_mask(pWindow->GetXkbState(), depressed, latched, locked, 0, 0, group);

            auto&& keyboardState = SR_PLATFORM_NS::GetOverriddenKeyboardState();
            if (!keyboardState) {
                keyboardState = SR_PLATFORM_NS::KeyboardState();
            }

            keyboardState->Set(
                SR_UTILS_NS::KeyCode::LCtrl,
                xkb_state_mod_name_is_active(pWindow->GetXkbState(), XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE)
            );
            keyboardState->Set(
                SR_UTILS_NS::KeyCode::LShift,
                xkb_state_mod_name_is_active(pWindow->GetXkbState(), XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE)
            );
            keyboardState->Set(
                SR_UTILS_NS::KeyCode::LAlt,
                xkb_state_mod_name_is_active(pWindow->GetXkbState(), XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE)
            );
            keyboardState->Set(
                SR_UTILS_NS::KeyCode::Super,
                xkb_state_mod_name_is_active(pWindow->GetXkbState(), XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE)
            );
        }

        void keyboard_enter(void* pData, wl_keyboard*, uint32_t serial, wl_surface*, wl_array* keys) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);
            pWindow->SetInputSerial(serial);
            pWindow->SetFocused(true);

            auto keyboardState = SR_PLATFORM_NS::KeyboardState();
            for (auto pKey = static_cast<uint32_t*>(keys->data); pKey && (const char*)pKey < (const char*)keys->data + keys->size; ++pKey) {
                if (auto keyCode = SR_UTILS_NS::KeyCodeFromEvdev(*pKey); keyCode != SR_UTILS_NS::KeyCode::None) {
                    keyboardState.Set(keyCode, true);
                }
            }
            SR_PLATFORM_NS::SetOverriddenKeyboardState(keyboardState);
        }

        void keyboard_leave(void* pData, wl_keyboard*, uint32_t serial, wl_surface*) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);
            pWindow->SetInputSerial(serial);
            pWindow->SetFocused(false);
        }

        void keyboard_key(void* pData, wl_keyboard*, uint32_t serial, uint32_t time, uint32_t key, uint32_t state) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);
            pWindow->SetInputSerial(serial);

            auto&& keyboardState = SR_PLATFORM_NS::GetOverriddenKeyboardState();
            if (!keyboardState) {
                keyboardState = SR_PLATFORM_NS::KeyboardState();
            }

            // const xkb_keysym_t* syms;
            // int numSyms = xkb_state_key_get_syms(pWindow->GetXkbState(), key + 8, &syms);
            // if (numSyms > 0) {
            //     for (int i = 0; i < numSyms; ++i) {
            //         auto keysym = syms[i];
            //         auto keyCode = SR_UTILS_NS::KeyCodeFromXkbKeysym(keysym);
            //         if (keyCode != SR_UTILS_NS::KeyCode::None) {
            //             keyboardState->Set(keyCode, state == WL_KEYBOARD_KEY_STATE_PRESSED);
            //         }
            //     }
            // }

            const bool pressed = (state == WL_KEYBOARD_KEY_STATE_PRESSED);

            const uint32_t xkbKey = key + 8;

            if (pWindow->GetXkbState()) {
                xkb_state_update_key(pWindow->GetXkbState(), xkbKey, pressed ? XKB_KEY_DOWN : XKB_KEY_UP);
            }

            if (auto keyCode = SR_UTILS_NS::KeyCodeFromEvdev(key); keyCode != SR_UTILS_NS::KeyCode::None) {
                keyboardState->Set(keyCode, pressed);
            }

            if (pressed && pWindow->GetXkbState()) {
                char utf8[64] = {};
                if (const int n = xkb_state_key_get_utf8(pWindow->GetXkbState(), xkbKey, utf8, sizeof(utf8)); n > 0) {
                    SR_UTILS_NS::InputTextEvent event;
                    event.SetText(SR_UTILS_NS::StringView(utf8, static_cast<size_t>(n)));
                    event.pSource = pWindow;
                    SR_UTILS_NS::Input::Instance().AddTextEvent(std::move(event));
                }
            }

            SR_PLATFORM_NS::SetOverriddenKeyboardState(keyboardState);
        }

        void keyboard_repeat_info(void* pData, wl_keyboard*, int32_t rate, int32_t delay) {
            // do nothing...
        }

        static const wl_keyboard_listener keyboard_listener = {
            .keymap = keyboard_keymap,
            .enter = keyboard_enter,
            .leave = keyboard_leave,
            .key = keyboard_key,
            .modifiers = keyboard_modifiers,
            .repeat_info = keyboard_repeat_info
        };

        void registry_add_object(
            void* pData, wl_registry* registry, uint32_t name, const char* interface, uint32_t version
        ) {
            SR_TRACY_ZONE;

            auto&& pWindow = static_cast<WaylandWindow*>(pData);

            if (strcmp(interface, wl_output_interface.name) == 0) {
                wl_output* pOutput = static_cast<wl_output*>(wl_registry_bind(registry, name, &wl_output_interface, 2));
                wl_output_add_listener(pOutput, &output_listener, pData);
                pWindow->AddOutput(WaylandWindow::Output{.name = name, .output = pOutput, .scale = 1});
            } else if (strcmp(interface, wl_data_device_manager_interface.name) == 0) {
                pWindow->SetDataDeviceManager(
                    static_cast<wl_data_device_manager*>(wl_registry_bind(registry, name, &wl_data_device_manager_interface, 1))
                );
            } else if (strcmp(interface, wp_fractional_scale_manager_v1_interface.name) == 0) {
                pWindow->SetFractionalScaleManager(
                    static_cast<wp_fractional_scale_manager_v1*>(
                        wl_registry_bind(registry, name, &wp_fractional_scale_manager_v1_interface, 1)
                    )
                );
            } else if (strcmp(interface, wp_viewporter_interface.name) == 0) {
                pWindow->SetViewporter(
                    static_cast<wp_viewporter*>(wl_registry_bind(registry, name, &wp_viewporter_interface, 1))
                );
            } else if (!strcmp(interface, wl_compositor_interface.name)) {
                pWindow->SetCompositor(
                    /// wl_surface.set_buffer_scale требует wl_compositor версии 3+
                    static_cast<wl_compositor*>(
                        wl_registry_bind(registry, name, &wl_compositor_interface, std::min(version, 4U))
                    )
                );
            } else if (strcmp(interface, wl_subcompositor_interface.name) == 0) {
                pWindow->SetSubCompositor(
                    static_cast<wl_subcompositor*>(wl_registry_bind(registry, name, &wl_subcompositor_interface, 1))
                );
            } else if (strcmp(interface, "xdg_wm_base") == 0) {
                pWindow->SetXdgWMBase(
                    static_cast<xdg_wm_base*>(
                        wl_registry_bind(registry, name, &xdg_wm_base_interface, std::min(version, 2U))
                    )
                );
                xdg_wm_base_add_listener(pWindow->GetXdgWMBase(), &xdg_wm_base_listener, pData);
            } else if (!strcmp(interface, wl_seat_interface.name)) {
                auto&& pSeat = static_cast<struct wl_seat*>(wl_registry_bind(registry, name, &wl_seat_interface, 1));
                pWindow->SetSeat(pSeat);
                wl_seat_add_listener(pSeat, &seat_listener, pData);
            } else if (strcmp(interface, wl_shm_interface.name) == 0) {
                auto&& pShm = static_cast<struct wl_shm*>(wl_registry_bind(registry, name, &wl_shm_interface, 1));
                pWindow->SetShm(pShm);
                // pWindow->SetCursorTheme(wl_cursor_theme_load(NULL, 32, pShm));
            } else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
                pWindow->SetXdgWMBase(
                    static_cast<xdg_wm_base*>(
                        wl_registry_bind(registry, name, &xdg_wm_base_interface, SR_MIN(version, 2))
                    )
                );
            } else if (strcmp(interface, zxdg_decoration_manager_v1_interface.name) == 0) {
                pWindow->SetDecorationManager(
                    static_cast<zxdg_decoration_manager_v1*>(
                        wl_registry_bind(registry, name, &zxdg_decoration_manager_v1_interface, 1)
                    )
                );
            } else if (strcmp(interface, zwp_pointer_constraints_v1_interface.name) == 0) {
                pWindow->SetPointerConstraints(
                    static_cast<zwp_pointer_constraints_v1*>(
                        wl_registry_bind(registry, name, &zwp_pointer_constraints_v1_interface, 1)
                    )
                );
            } else if (strcmp(interface, zwp_relative_pointer_manager_v1_interface.name) == 0) {
                pWindow->SetRelativePointerManager(
                    static_cast<zwp_relative_pointer_manager_v1*>(
                        wl_registry_bind(registry, name, &zwp_relative_pointer_manager_v1_interface, 1)
                    )
                );
            }
        }

        void registry_remove_object(void* data, wl_registry*, uint32_t name) {
            static_cast<WaylandWindow*>(data)->RemoveOutput(name);
        }

        void seat_capabilities(void* pData, wl_seat* pSeat, uint32_t capabilities) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);
            if ((capabilities & WL_SEAT_CAPABILITY_POINTER) && !pWindow->GetPointer()) {
                wl_pointer* pointer = wl_seat_get_pointer(pSeat);
                wl_pointer_add_listener(pointer, &pointer_listener, pData);
                if (!pWindow->GetCursorSurface()) {
                    pWindow->SetCursorSurface(wl_compositor_create_surface(pWindow->GetCompositor()));
                }
                pWindow->SetCursorPointer(pointer);
            }
            else if (!(capabilities & WL_SEAT_CAPABILITY_POINTER) && pWindow->GetPointer()) {
                if (pWindow->IsCursorLocked()) {
                    pWindow->UnlockPointer();
                }
                wl_pointer_destroy(pWindow->GetPointer());
                pWindow->SetCursorPointer(nullptr);
                pWindow->SetPointerSurface(nullptr);
            }

            if ((capabilities & WL_SEAT_CAPABILITY_KEYBOARD) && !pWindow->GetKeyboard()) {
                auto&& pKeyboard = wl_seat_get_keyboard(pSeat);
                pWindow->SetKeyboard(pKeyboard);
                wl_keyboard_add_listener(pKeyboard, &keyboard_listener, pData);
            }
            else if (!(capabilities & WL_SEAT_CAPABILITY_KEYBOARD) && pWindow->GetKeyboard()) {
                wl_keyboard_destroy(pWindow->GetKeyboard());
                pWindow->SetKeyboard(nullptr);
                SR_PLATFORM_NS::SetOverriddenKeyboardState(SR_PLATFORM_NS::KeyboardState());
            }
        }

        void pointer_enter(
            void* pData, wl_pointer* pointer, uint32_t serial, wl_surface* surface, wl_fixed_t x, wl_fixed_t y
        ) {
            SR_TRACY_ZONE;

            auto&& pWindow = static_cast<WaylandWindow*>(pData);

            pWindow->SetPointerEnterSerial(serial);
            pWindow->SetPointerSurface(surface);
            pWindow->SetPointerPosition(wl_fixed_to_double(x), wl_fixed_to_double(y));
            pWindow->UpdateCursor();
        }

        void pointer_leave(void* data, wl_pointer* pointer, uint32_t serial, wl_surface* surface) {
            static_cast<WaylandWindow*>(data)->SetPointerSurface(nullptr);
        }

        void pointer_motion(void* pData, wl_pointer* pointer, uint32_t time, wl_fixed_t sx, wl_fixed_t sy) {
            SR_TRACY_ZONE;

            auto&& pWindow = static_cast<WaylandWindow*>(pData);

            const float_t x = wl_fixed_to_double(sx);
            const float_t y = wl_fixed_to_double(sy);
            pWindow->SetPointerPosition(x, y);

            auto&& mouseState = SR_PLATFORM_NS::GetOverriddenMouseState();
            if (!mouseState) {
                mouseState = SR_PLATFORM_NS::MouseState();
            }
            /// Движок работает в пикселях буфера (как Win32/X11), Wayland присылает логические координаты
            mouseState->position = pWindow->PointerToClientPosition(SR_MATH_NS::FVector2(x, y));
            SR_PLATFORM_NS::SetOverriddenMouseState(mouseState);
        }

        void pointer_button(
            void* data, wl_pointer* pointer, uint32_t serial, uint32_t time, uint32_t button, uint32_t state
        ) {
            SR_TRACY_ZONE;

            auto&& pWindow = static_cast<WaylandWindow*>(data);
            pWindow->SetInputSerial(serial);

            if (button == BTN_LEFT && state == WL_POINTER_BUTTON_STATE_PRESSED &&
                pWindow->HandleDecorationButton(serial)) {
                return;
            }

            auto&& mouseState = SR_PLATFORM_NS::GetOverriddenMouseState();
            if (!mouseState) {
                mouseState = SR_PLATFORM_NS::MouseState();
            }

            bool pressed = (state == WL_POINTER_BUTTON_STATE_PRESSED);

            switch (button) {
            case BTN_LEFT:
                mouseState->buttonStates[0] = pressed;
                break;
            case BTN_RIGHT:
                mouseState->buttonStates[1] = pressed;
                break;
            case BTN_MIDDLE:
                mouseState->buttonStates[2] = pressed;
                break;
            case BTN_SIDE:
                mouseState->buttonStates[3] = pressed;
                break;
            case BTN_EXTRA:
                mouseState->buttonStates[4] = pressed;
                break;
            default:
                break;
            }

            SR_PLATFORM_NS::SetOverriddenMouseState(mouseState);
        }

        void pointer_axis(void* pData, wl_pointer*, uint32_t time, uint32_t axis, wl_fixed_t value) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);

            const float_t v = wl_fixed_to_double(value);

            switch (axis) {
            case WL_POINTER_AXIS_VERTICAL_SCROLL:
                if (auto&& callback = pWindow->GetScrollCallback()) {
                    callback(pWindow, 0, -v);
                }
                break;
            case WL_POINTER_AXIS_HORIZONTAL_SCROLL:
                if (auto&& callback = pWindow->GetScrollCallback()) {
                    callback(pWindow, v, 0);
                }
                break;
            default:
                break;
            }
        }

        void xdg_surface_handle_configure(void* data, xdg_surface* xdg_surface, uint32_t serial) {
            SR_TRACY_ZONE;

            xdg_surface_ack_configure(xdg_surface, serial);
            auto&& pWindow = static_cast<WaylandWindow*>(data);

            if (pWindow->GetClientSurface()) {
                wl_surface_commit(pWindow->GetClientSurface());
            }
            wl_surface_commit(pWindow->GetSurface());
            wl_display_flush(pWindow->GetDisplay());
            pWindow->SetWaitingForConfigure(false);
        }

        void xdg_toplevelconfigure_bounds(void*, xdg_toplevel*, int32_t, int32_t) {
            // do nothing...
        }

        void xdg_toplevel_handle_configure(void* data, xdg_toplevel*, int32_t width, int32_t height, wl_array* states) {
            SR_TRACY_ZONE;

            auto&& pWindow = static_cast<WaylandWindow*>(data);

            int activated = 0;
            int maximized = 0;
            int fullscreen = 0;
            int resizing = 0;
            int floating = 1;
            const uint32_t* state = nullptr;
            for (state = static_cast<uint32_t*>((states)->data);
                 (states)->size != 0 && (const char*)state < ((const char*)(states)->data + (states)->size);
                 (state)++) {
                switch (*static_cast<const uint32_t*>(state)) {
                case XDG_TOPLEVEL_STATE_ACTIVATED:
                    activated = 1;
                    break;
                case XDG_TOPLEVEL_STATE_RESIZING:
                    resizing = 1;
                    break;
                case XDG_TOPLEVEL_STATE_MAXIMIZED:
                    maximized = 1;
                    break;
                case XDG_TOPLEVEL_STATE_FULLSCREEN:
                    fullscreen = 1;
                    break;

                case XDG_TOPLEVEL_STATE_TILED_LEFT:
                case XDG_TOPLEVEL_STATE_TILED_RIGHT:
                case XDG_TOPLEVEL_STATE_TILED_TOP:
                case XDG_TOPLEVEL_STATE_TILED_BOTTOM:
                    floating = 0;
                    break;
                }
            }

            /// configure всегда содержит полный набор состояний окна
            if (pWindow->IsMaximized() != static_cast<bool>(maximized)) {
                pWindow->SetMaximized(maximized);
                SR_LOG("xdg_toplevel_handle_configure() : window {}", maximized ? "maximized" : "unmaximized");
            }

            if (pWindow->IsFullScreen() != static_cast<bool>(fullscreen)) {
                pWindow->SetFullScreenState(fullscreen);
                SR_LOG("xdg_toplevel_handle_configure() : fullscreen {}", fullscreen ? "enabled" : "disabled");
            }

            pWindow->SetFocused(activated != 0);
            pWindow->SetPendingSize({width, height});

            // resize window
            /*if (activated || resizing || maximized || fullscreen || currentMaximized != pWindow->IsMaximized()) {
                if (width > 0 && height > 0 && (pWindow->GetCompositeWidth() != width || pWindow->GetCompositeHeight()
            != height)) { SR_LOG("xdg_toplevel_handle_configure() : resizing window to {}x{}", width, height);

                    int clientWidth = width;
                    int clientHeight = height;
                    if (pWindow->IsUseClientDecorations()) {
                        clientWidth = width - (DECORATIONS_BAR_SIZE * 2);
                        clientHeight = height - (DECORATIONS_BAR_SIZE + DECORATIONS_TOPBAR_SIZE);
                    }
                    pWindow->InternalSetWindowSize(clientWidth, clientHeight);

                    if (pWindow->IsUseClientDecorations()) {
                        pWindow->ResizeSurfaceBuffer(&pWindow->GetClientSurfaceBuffer(), pWindow->GetClientSurface());
                        wl_surface_damage(pWindow->GetClientSurface(), 0, 0, pWindow->GetClientSurfaceBuffer().width,
            pWindow->GetClientSurfaceBuffer().height); wl_surface_commit(pWindow->GetClientSurface());
                    }

                    pWindow->ResizeSurfaceBuffer(&pWindow->GetSurfaceBuffer(), pWindow->GetSurface());
                    // TODO: if (useClientDecorations)
                    //    DrawButtons();
                    wl_surface_damage(pWindow->GetSurface(), 0, 0, pWindow->GetSurfaceBuffer().width,
            pWindow->GetSurfaceBuffer().height); wl_surface_commit(pWindow->GetSurface());

                    wl_display_flush(pWindow->GetDisplay());
                }
            }*/
        }

        void surface_enter(void* pData, wl_surface*, wl_output* output) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);
            pWindow->AddEnteredOutput(output);
            pWindow->RecalculateScale();
        }

        void surface_leave(void* pData, wl_surface*, wl_output* output) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);
            pWindow->RemoveEnteredOutput(output);
            pWindow->RecalculateScale();
        }

        static const wl_surface_listener surface_listener = {.enter = surface_enter, .leave = surface_leave};

        void xdg_toplevel_handle_close(void* pData, xdg_toplevel*) {
            SR_LOG("xdg_toplevel_handle_close() : window close requested by compositor");
            static_cast<WaylandWindow*>(pData)->RequestClose();
        }

        void xdg_wm_base_ping(void*, xdg_wm_base* base, uint32_t serial) { xdg_wm_base_pong(base, serial); }

        void decoration_handle_configure(void* data, zxdg_toplevel_decoration_v1*, uint32_t mode) {
            static_cast<WaylandWindow*>(data)->SetDecorationMode(static_cast<zxdg_toplevel_decoration_v1_mode>(mode));
            switch (mode) {
            case ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE:
                SR_LOG("decoration_handle_configure() : client-side decorations requested by compositor");
                break;
            case ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE:
                SR_LOG("decoration_handle_configure() : server-side decorations requested by compositor");
                break;
            default:
                SRHalt("decoration_handle_configure() : unknown decoration mode {}", static_cast<int32_t>(mode));
                break;
            }
        }

        static const zxdg_toplevel_decoration_v1_listener decoration_listener = {
            .configure = decoration_handle_configure
        };

        bool CreateSurfaceBuffer(
            WaylandWindow::SurfaceBuffer* buffer, wl_shm* shm, struct wl_surface* surface, const char* name,
            uint32_t color, int poolCapacity
        ) {
            SR_TRACY_ZONE; 

            SR_LOG(
                "WaylandWindow::CreateSurfaceBuffer() : creating surface buffer ({}x{}, name={}, poolCapacity={})",
                buffer->width, buffer->height, name ? name : "unnamed", poolCapacity
            );

            buffer->stride = buffer->width * sizeof(uint32_t);
            buffer->size = buffer->height * buffer->stride;

            if (poolCapacity < buffer->size) {
                poolCapacity = buffer->size;
            }
            buffer->poolCapacity = poolCapacity;

            /// only create new file if needed
            if (buffer->fd < 0) {
                buffer->fd = memfd_create(name ? name : "SREngineWaylandBuffer", MFD_CLOEXEC);
                if (buffer->fd < 0) {
                    SR_ERROR(
                        "WaylandWindow::CreateSurfaceBuffer() : failed to create shm file! Error: {}",
                        GetErrnoDescription(errno)
                    );
                    return false;
                }
            }

            if (ftruncate(buffer->fd, buffer->poolCapacity) < 0) {
                SR_ERROR(
                    "WaylandWindow::CreateSurfaceBuffer() : failed to set shm file size! Error: {}",
                    GetErrnoDescription(errno)
                );
                return false;
            }

            void* pPixels = mmap(NULL, buffer->poolCapacity, PROT_READ | PROT_WRITE, MAP_SHARED, buffer->fd, 0);
            if (pPixels == MAP_FAILED) {
                SR_ERROR(
                    "WaylandWindow::CreateSurfaceBuffer() : failed to map shm file! Error: {}",
                    GetErrnoDescription(errno)
                );
                return false;
            }
            buffer->pixels = static_cast<uint32_t*>(pPixels);

            for (int i = 0; i < buffer->width * buffer->height; ++i) {
                buffer->pixels[i] = color;
            }

            buffer->pool = wl_shm_create_pool(shm, buffer->fd, buffer->poolCapacity);
            buffer->buffer = wl_shm_pool_create_buffer(
                buffer->pool, 0, buffer->width, buffer->height, buffer->stride, WL_SHM_FORMAT_XRGB8888
            );
            buffer->color = color;

            wl_surface_attach(surface, buffer->buffer, 0, 0);
            SR_LOG(
                "WaylandWindow::CreateSurfaceBuffer() : created surface buffer ({}x{}, fd={}, poolCapacity={})",
                buffer->width, buffer->height, buffer->fd, buffer->poolCapacity
            );
            return true;
        }

        void fractional_preferred_scale(void* pData, wp_fractional_scale_v1*, const uint32_t scale) {
            auto&& pWindow = static_cast<WaylandWindow*>(pData);
            pWindow->SetFractionalScale(static_cast<int32_t>(scale));
            pWindow->RecalculateScale();
        }

        static const wp_fractional_scale_v1_listener fractional_listener = {
            .preferred_scale = fractional_preferred_scale
        };

        /// ========= Pointer constraints / relative pointer protocol listeners =========

        void relative_pointer_motion(
            void* pData, zwp_relative_pointer_v1* /*pointer*/, uint32_t /*timeHi*/, uint32_t /*timeLo*/, wl_fixed_t dx,
            wl_fixed_t dy, wl_fixed_t /*dxUnaccel*/, wl_fixed_t /*dyUnaccel*/
        ) {
            SR_PLATFORM_NS::AccumulateMouseDelta(
                {static_cast<float>(wl_fixed_to_double(dx)), static_cast<float>(wl_fixed_to_double(dy))}
            );
        }

        static const zwp_relative_pointer_v1_listener relative_pointer_listener = {
            .relative_motion = relative_pointer_motion
        };

        void locked_pointer_locked(void* /*pData*/, zwp_locked_pointer_v1* /*lockedPointer*/) {
            /// Pointer is now locked by the compositor
        }

        void locked_pointer_unlocked(void* /*pData*/, zwp_locked_pointer_v1* /*lockedPointer*/) {
            /// Pointer was unlocked by the compositor (e.g. surface lost focus)
        }

        static const zwp_locked_pointer_v1_listener locked_pointer_listener = {
            .locked = locked_pointer_locked, .unlocked = locked_pointer_unlocked
        };
    } // namespace Details

    int32_t WaylandWindow::ToBufferSize(int32_t logicalSize) const {
        return (logicalSize * m_bufferScale + SCALE_UNIT / 2) / SCALE_UNIT;
    }

    void WaylandWindow::ApplySurfaceScale(
        wl_surface* pSurface, wp_viewport* pViewport, int32_t logicalWidth, int32_t logicalHeight
    ) {
        if (pViewport) {
            wp_viewport_set_destination(pViewport, logicalWidth, logicalHeight);
        } else {
            wl_surface_set_buffer_scale(pSurface, m_bufferScale / SCALE_UNIT);
        }
    }

    void WaylandWindow::InternalSetWindowSize(int logicalWidth, int logicalHeight) {
        SR_TRACY_ZONE;

        /// Область рендера - в пикселях буфера,
        /// композитный размер и прямоугольники CSD - в логических координатах поверхности
        m_internalWidth = ToBufferSize(logicalWidth);
        m_internalHeight = ToBufferSize(logicalHeight);

        if (m_useClientDecorations) {
            m_compositeWidth = logicalWidth + (DECORATIONS_BAR_SIZE * 2);
            m_compositeHeight = logicalHeight + (DECORATIONS_BAR_SIZE + DECORATIONS_TOPBAR_SIZE);
            m_surfaceBuffer.width = ToBufferSize(m_compositeWidth);
            m_surfaceBuffer.height = ToBufferSize(m_compositeHeight);

            // CSD rects
            m_clientRectDragTopBar = SR_MATH_NS::IRect(0, 0, m_compositeWidth, DECORATIONS_TOPBAR_SIZE);

            m_clientRectResizeLeftBar = SR_MATH_NS::IRect(0, 0, DECORATIONS_BAR_SIZE, m_compositeHeight);
            m_clientRectResizeRightBar =
                SR_MATH_NS::IRect(m_compositeWidth - DECORATIONS_BAR_SIZE, 0, DECORATIONS_BAR_SIZE, m_compositeHeight);
            m_clientRectResizeBottomBar =
                SR_MATH_NS::IRect(0, m_compositeHeight - DECORATIONS_BAR_SIZE, m_compositeWidth, DECORATIONS_BAR_SIZE);
            m_clientRectResizeTopBar = SR_MATH_NS::IRect(0, 0, m_compositeWidth, DECORATIONS_BAR_SIZE);

            m_clientRectResizeTopLeft = SR_MATH_NS::IRect(0, 0, DECORATIONS_BAR_SIZE, DECORATIONS_BAR_SIZE);
            m_clientRectResizeTopRight = SR_MATH_NS::IRect(
                m_compositeWidth - DECORATIONS_BAR_SIZE, 0, DECORATIONS_BAR_SIZE, DECORATIONS_BAR_SIZE
            );
            m_clientRectResizeBottomLeft = SR_MATH_NS::IRect(
                0, m_compositeHeight - DECORATIONS_BAR_SIZE, DECORATIONS_BAR_SIZE, DECORATIONS_BAR_SIZE
            );
            m_clientRectResizeBottomRight = SR_MATH_NS::IRect(
                m_compositeWidth - DECORATIONS_BAR_SIZE, m_compositeHeight - DECORATIONS_BAR_SIZE, DECORATIONS_BAR_SIZE,
                DECORATIONS_BAR_SIZE
            );

            int x = m_compositeWidth - (24 + 4);
            m_clientRectButtonClose = SR_MATH_NS::IRect(x, 4, 24, 24);
            x -= 24 + 4;
            m_clientRectButtonMax = SR_MATH_NS::IRect(x, 4, 24, 24);
            x -= 24 + 4;
            m_clientRectButtonMin = SR_MATH_NS::IRect(x, 4, 24, 24);
        } else {
            m_compositeWidth = logicalWidth;
            m_compositeHeight = logicalHeight;
        }
    }

    bool WaylandWindow::ResizeSurfaceBuffer(SurfaceBuffer* pBuffer, wl_surface* pSurface) {
        SR_TRACY_ZONE;

        if (!pBuffer->pool || pBuffer->fd < 0) {
            SR_ERROR("WaylandWindow::ResizeSurfaceBuffer() : surface buffer is not created!");
            return false;
        }

        const int newStride = pBuffer->width * static_cast<int>(sizeof(uint32_t));
        const int newSize = pBuffer->height * newStride;

        if (newSize > pBuffer->poolCapacity) {
            /// wl_shm_pool can only grow, reserve some space for further resizes
            const int newPoolCapacity = (newSize * 2 + 4095) & ~4095;

            munmap(pBuffer->pixels, pBuffer->poolCapacity);
            pBuffer->pixels = nullptr;

            if (ftruncate(pBuffer->fd, newPoolCapacity) < 0) {
                SR_ERROR(
                    "WaylandWindow::ResizeSurfaceBuffer() : failed to grow shm file! Error: {}",
                    Details::GetErrnoDescription(errno)
                );
                return false;
            }

            void* pPixels = mmap(NULL, newPoolCapacity, PROT_READ | PROT_WRITE, MAP_SHARED, pBuffer->fd, 0);
            if (pPixels == MAP_FAILED) {
                SR_ERROR(
                    "WaylandWindow::ResizeSurfaceBuffer() : failed to map shm file! Error: {}",
                    Details::GetErrnoDescription(errno)
                );
                return false;
            }

            pBuffer->pixels = static_cast<uint32_t*>(pPixels);
            pBuffer->poolCapacity = newPoolCapacity;
            wl_shm_pool_resize(pBuffer->pool, pBuffer->poolCapacity);
        }

        pBuffer->stride = newStride;
        pBuffer->size = newSize;

        for (int32_t i = 0; i < pBuffer->width * pBuffer->height; ++i) {
            pBuffer->pixels[i] = pBuffer->color;
        }

        wl_buffer* pOldBuffer = pBuffer->buffer;

        pBuffer->buffer = wl_shm_pool_create_buffer(
            pBuffer->pool, 0, pBuffer->width, pBuffer->height, pBuffer->stride, WL_SHM_FORMAT_XRGB8888
        );

        if (pOldBuffer) {
            wl_buffer_destroy(pOldBuffer);
        }

        wl_surface_attach(pSurface, pBuffer->buffer, 0, 0);

        return true;
    }

    void WaylandWindow::RecalculateScale() {
        SR_TRACY_ZONE;

        int max_scale = 1;

        for (wl_output* pOutput : m_enteredOutputs) {
            max_scale = std::max(max_scale, FindOutput(pOutput).scale);
        }

        /// wl_surface.set_buffer_scale принимает только целый масштаб, дробный возможен лишь через wp_viewport
        const bool isFractional = m_viewporter && m_fractionalScaleValue > 0;
        m_scale = isFractional ? m_fractionalScaleValue : max_scale * SCALE_UNIT;

        SR_LOG("WaylandWindow::RecalculateScale() : recalculated scale to {}",
            static_cast<float_t>(m_scale) / static_cast<float_t>(SCALE_UNIT));
    }

    SR_MATH_NS::IVector2 WaylandWindow::GetMaxOutputResolution() const {
        int maxArea = 0;
        SR_MATH_NS::IVector2 best(1920, 1080);
        for (auto&& out : m_outputs) {
            if (out.width > 0 && out.height > 0) {
                int area = out.width * out.height;
                if (area > maxArea) {
                    maxArea = area;
                    best = {out.width, out.height};
                }
            }
        }

        return best;
    }

    SR_UTILS_NS::Vector<SR_MATH_NS::UVector2> WaylandWindow::GetScreenResolutionsNative() const {
        SR_UTILS_NS::Vector<SR_MATH_NS::UVector2> resolutions;
        for (auto&& output : m_outputs) {
            if (output.width > 0 && output.height > 0) {
                resolutions.emplace_back(static_cast<uint32_t>(output.width), static_cast<uint32_t>(output.height));
            }
        }
        return resolutions;
    }

    float_t WaylandWindow::GetScreenDPI() const {
        /// DPI системного масштаба, а не физический: 96 соответствует масштабу 100%
        return 96.f * GetScale();
    }

    bool WaylandWindow::DoWaylandPollEvents() {
        SR_TRACY_ZONE;

        if (wl_display_dispatch_pending(m_display) < 0) {
            m_isClosed = true;
            m_isValid = false;
            return false;
        }

        while (wl_display_prepare_read(m_display) != 0) {
            if (wl_display_dispatch_pending(m_display) < 0) {
                m_isClosed = true;
                m_isValid = false;
                return false;
            }
        }

        if (wl_display_flush(m_display) < 0 && errno != EAGAIN) {
            wl_display_cancel_read(m_display);
            SR_ERROR("WaylandWindow::DoWaylandPollEvents() : failed to flush events. Error: {}", Details::GetErrnoDescription(errno));
            m_isClosed = true;
            m_isValid = false;
            return false;
        }

        pollfd descriptor = {
            .fd = wl_display_get_fd(m_display),
            .events = POLLIN,
            .revents = 0
        };

        int32_t pollResult = 0;
        do {
            pollResult = poll(&descriptor, 1, 0);
        } while (pollResult < 0 && errno == EINTR);

        if (pollResult < 0 || (descriptor.revents & (POLLERR | POLLNVAL | POLLHUP))) {
            wl_display_cancel_read(m_display);
            SR_ERROR("WaylandWindow::DoWaylandPollEvents() : failed to poll display. Error: {}", Details::GetErrnoDescription(errno));
            m_isClosed = true;
            m_isValid = false;
            return false;
        }

        if (pollResult > 0 && (descriptor.revents & POLLIN)) {
            if (wl_display_read_events(m_display) < 0) {
                SR_ERROR(
                    "WaylandWindow::DoWaylandPollEvents() : failed to read events. Error: {}",
                    Details::GetErrnoDescription(wl_display_get_error(m_display))
                );
                m_isClosed = true;
                m_isValid = false;
                return false;
            }
        }
        else {
            wl_display_cancel_read(m_display);
        }

        if (wl_display_dispatch_pending(m_display) < 0) {
            m_isClosed = true;
            m_isValid = false;
            return false;
        }

        return true;
    }

    void WaylandWindow::ThreadFunction() {
        SR_LOG("WaylandWindow::ThreadFunction() : thread started.");

        while (m_isValid && !m_isClosed) {
            DoWaylandPollEvents();
        }

        SR_LOG("WaylandWindow::ThreadFunction() : thread finished.");
    }

    bool WaylandWindow::Initialize(
        const SR_UTILS_NS::String& name, const SR_MATH_NS::IVector2& position, const SR_MATH_NS::UVector2& size,
        bool fullScreen, bool resizable
    ) {
        SR_TRACY_ZONE;

        m_display = wl_display_connect(NULL);
        if (!m_display) {
            SR_ERROR("WaylandWindow::Initialize() : failed to connect to Wayland display!");
            return false;
        }

        /// keymap может прийти уже во время roundtrip-ов реестра
        m_xkbContext = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        m_clipboard = new WaylandClipboardState();

        /// que registry
        m_registry = wl_display_get_registry(m_display);
        wl_registry_add_listener(m_registry, &Details::registry_listener, this);
        wl_display_roundtrip(m_display);
        wl_display_roundtrip(m_display); // second roundtrip: output mode events arrive after bind is processed
        m_useClientDecorations = (m_decorationManager == nullptr) ? 1 : 0;
        if (m_useClientDecorations) {
            SR_LOG("WaylandWindow::Initialize() : using client-side decorations.");
        } else {
            SR_LOG("WaylandWindow::Initialize() : using server-side decorations.");
        }

        if (!m_compositor || !m_xdgWMBase || !m_shm) {
            SR_ERROR("WaylandWindow::Initialize() : compositor does not provide required globals (wl_compositor, xdg_wm_base, wl_shm)!");
            return false;
        }

        if (m_useClientDecorations && !m_subCompositor) {
            SR_ERROR("WaylandWindow::Initialize() : client-side decorations require wl_subcompositor!");
            return false;
        }

        if (m_clipboard && m_clipboard->pManager && m_seat) {
            m_clipboard->pDevice = wl_data_device_manager_get_data_device(m_clipboard->pManager, m_seat);
            wl_data_device_add_listener(m_clipboard->pDevice, &Details::dataDeviceListener, m_clipboard.Get());
        }

        /// create window
        m_surfaceBuffer.fd = -1;
        m_clientSurfaceBuffer.fd = -1;

        m_isResizable = resizable;
        InternalSetWindowSize(static_cast<int32_t>(size.x), static_cast<int32_t>(size.y));

        m_surface = wl_compositor_create_surface(m_compositor);
        m_xdgSurface = xdg_wm_base_get_xdg_surface(m_xdgWMBase, m_surface);
        m_xdgToplevel = xdg_surface_get_toplevel(m_xdgSurface);

        wl_surface_add_listener(m_surface, &Details::surface_listener, this);

        if (m_fractionalScaleManager) {
            m_fractionalScale =
                wp_fractional_scale_manager_v1_get_fractional_scale(m_fractionalScaleManager, m_surface);
            wp_fractional_scale_v1_add_listener(m_fractionalScale, &Details::fractional_listener, this);
        }

        if (m_viewporter) {
            m_viewport = wp_viewporter_get_viewport(m_viewporter, m_surface);
        }

        xdg_surface_add_listener(m_xdgSurface, &Details::xdg_surface_listener, this);
        xdg_toplevel_add_listener(m_xdgToplevel, &Details::xdg_toplevel_listener, this);

        xdg_toplevel_set_title(m_xdgToplevel, name.c_str());
        xdg_toplevel_set_app_id(m_xdgToplevel, "SREngine");
        xdg_toplevel_set_min_size(m_xdgToplevel, 300, 300);

        if (fullScreen) {
            xdg_toplevel_set_fullscreen(m_xdgToplevel, nullptr);
        }

        /// get server-side decorations
        if (!m_useClientDecorations && m_decorationManager) {
            m_decoration = zxdg_decoration_manager_v1_get_toplevel_decoration(m_decorationManager, m_xdgToplevel);
            zxdg_toplevel_decoration_v1_add_listener(m_decoration, &Details::decoration_listener, this);
        }

        m_waitingForConfigure = true;
        wl_surface_commit(m_surface);
        SR_LOG("WaylandWindow::Initialize() : waiting for Wayland configuration...");
        while (m_waitingForConfigure) {
            if (wl_display_roundtrip(m_display) < 0) {
                SR_ERROR("WaylandWindow::Initialize() : failed to receive Wayland configuration, display error: {}",
                    wl_display_get_error(m_display));
                return false;
            }
        }
        SR_LOG("WaylandWindow::Initialize() : initial Wayland configuration acknowledged.");

        /// Поверхностью рендера владеет свопчейн Vulkan, прикрепление к ней wl_buffer ломает WSI
        /// (VK_ERROR_OUT_OF_DATE_KHR при present). shm-буфер нужен только поверхности клиентских декораций.
        if (m_useClientDecorations) {
            const SR_MATH_NS::IVector2 maxRes = GetMaxOutputResolution();
            const int poolCapacity = maxRes.x * maxRes.y * static_cast<int>(sizeof(uint32_t));
            if (!Details::CreateSurfaceBuffer(
                    &m_surfaceBuffer, GetShm(), m_surface, "WaylandClientWindow_Decorations",
                    Details::ToColor(127, 127, 127, 255), poolCapacity
                )) {
                SR_ERROR("WaylandWindow::Initialize() : failed to create surface buffer!");
                return false;
            }

            m_clientSurface = wl_compositor_create_surface(m_compositor);
            if (m_viewporter) {
                m_clientViewport = wp_viewporter_get_viewport(m_viewporter, m_clientSurface);
            }
            m_clientSubSurface = wl_subcompositor_get_subsurface(m_subCompositor, m_clientSurface, m_surface);
            wl_subsurface_set_desync(m_clientSubSurface);
            wl_subsurface_set_position(m_clientSubSurface, DECORATIONS_BAR_SIZE, DECORATIONS_TOPBAR_SIZE);
            /// TODO: DrawButtons();

            wl_surface_damage(m_surface, 0, 0, m_compositeWidth, m_compositeHeight);
        }

        wl_surface_commit(m_surface);
        wl_display_flush(m_display);

        m_isValid = true;
        m_isInitialized = true;

        auto&& keyboardState = SR_PLATFORM_NS::GetOverriddenKeyboardState();
        if (!keyboardState) {
            SR_PLATFORM_NS::SetOverriddenKeyboardState(SR_PLATFORM_NS::KeyboardState());
        }
        if (!SR_PLATFORM_NS::GetOverriddenMouseState()) {
            SR_PLATFORM_NS::SetOverriddenMouseState(SR_PLATFORM_NS::MouseState());
        }

        RegisterPlatformCallbacks();
        return true;
    }

    WaylandWindow::Output& WaylandWindow::FindOutput(wl_output* pOutput) {
        for (auto&& output : m_outputs) {
            if (output.output == pOutput) {
                return output;
            }
        }
        SRHalt("WaylandWindow::FindOutput() : failed to find output for wl_output {}!", static_cast<void*>(pOutput));
        static Output dummy;
        return dummy;
    }

    void WaylandWindow::RemoveOutput(uint32_t name) {
        for (uint32_t i = 0; i < m_outputs.size(); ++i) {
            if (m_outputs[i].name != name) {
                continue;
            }

            m_enteredOutputs.erase(m_outputs[i].output);
            if (m_outputs[i].output) {
                wl_output_destroy(m_outputs[i].output);
            }
            m_outputs.erase(m_outputs.begin() + i);
            RecalculateScale();
            return;
        }
    }

    bool WaylandWindow::HandleDecorationButton(uint32_t serial) {
        if (!m_useClientDecorations || m_pointerSurface != m_surface || !m_seat || !m_xdgToplevel || m_cursorLocked) {
            return false;
        }

        uint32_t edge = XDG_TOPLEVEL_RESIZE_EDGE_NONE;
        if (m_clientRectResizeTopLeft.IsInside(m_pointerPosition)) {
            edge = XDG_TOPLEVEL_RESIZE_EDGE_TOP_LEFT;
        } else if (m_clientRectResizeTopRight.IsInside(m_pointerPosition)) {
            edge = XDG_TOPLEVEL_RESIZE_EDGE_TOP_RIGHT;
        } else if (m_clientRectResizeBottomLeft.IsInside(m_pointerPosition)) {
            edge = XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT;
        } else if (m_clientRectResizeBottomRight.IsInside(m_pointerPosition)) {
            edge = XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_RIGHT;
        } else if (m_clientRectResizeLeftBar.IsInside(m_pointerPosition)) {
            edge = XDG_TOPLEVEL_RESIZE_EDGE_LEFT;
        } else if (m_clientRectResizeRightBar.IsInside(m_pointerPosition)) {
            edge = XDG_TOPLEVEL_RESIZE_EDGE_RIGHT;
        } else if (m_clientRectResizeTopBar.IsInside(m_pointerPosition)) {
            edge = XDG_TOPLEVEL_RESIZE_EDGE_TOP;
        } else if (m_clientRectResizeBottomBar.IsInside(m_pointerPosition)) {
            edge = XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM;
        }

        if (edge != XDG_TOPLEVEL_RESIZE_EDGE_NONE) {
            if (!m_isResizable) {
                return false;
            }
            xdg_toplevel_resize(m_xdgToplevel, m_seat, serial, edge);
        } else if (m_clientRectDragTopBar.IsInside(m_pointerPosition)) {
            xdg_toplevel_move(m_xdgToplevel, m_seat, serial);
        } else {
            return false;
        }

        wl_display_flush(m_display);
        return true;
    }

    void WaylandWindow::SetDataDeviceManager(wl_data_device_manager* pManager) {
        if (m_clipboard) {
            m_clipboard->pManager = pManager;
        }
    }

    void WaylandWindow::RegisterPlatformCallbacks() {
        SR_PLATFORM_NS::WaylandPlatformCallbacks callbacks;
        callbacks.pUserData = this;
        callbacks.SetCursorVisible = [](void* pUserData, bool isVisible) {
            static_cast<WaylandWindow*>(pUserData)->SetCursorVisibleNative(isVisible);
        };
        callbacks.ShowWindow = [](void* pUserData, void* pHandle, SR_PLATFORM_NS::ShowWindowActionType action) {
            static_cast<WaylandWindow*>(pUserData)->ShowWindowNative(pHandle, action);
        };
        callbacks.TextToClipboard = [](void* pUserData, const SR_UTILS_NS::String& text) {
            static_cast<WaylandWindow*>(pUserData)->TextToClipboardNative(text);
        };
        callbacks.GetClipboardText = [](void* pUserData) {
            return static_cast<WaylandWindow*>(pUserData)->GetClipboardTextNative();
        };
        callbacks.ClearClipboard = [](void* pUserData) {
            static_cast<WaylandWindow*>(pUserData)->ClearClipboardNative();
        };
        callbacks.CopyFilesToClipboard = [](void* pUserData, const SR_UTILS_NS::Vector<SR_UTILS_NS::Path>& paths) {
            static_cast<WaylandWindow*>(pUserData)->CopyFilesToClipboardNative(paths);
        };
        callbacks.PasteFilesFromClipboard = [](void* pUserData, const SR_UTILS_NS::Path& destination) {
            static_cast<WaylandWindow*>(pUserData)->PasteFilesFromClipboardNative(destination);
        };
        callbacks.GetScreenResolution = [](void* pUserData) {
            return static_cast<WaylandWindow*>(pUserData)->GetMaxOutputResolution().Cast<uint32_t>();
        };
        callbacks.GetScreenResolutions = [](void* pUserData) {
            return static_cast<WaylandWindow*>(pUserData)->GetScreenResolutionsNative();
        };
        callbacks.GetScreenDPI = [](void* pUserData) {
            return static_cast<double_t>(static_cast<WaylandWindow*>(pUserData)->GetScreenDPI());
        };
        SR_PLATFORM_NS::SetWaylandPlatformCallbacks(callbacks);
    }

    void WaylandWindow::UpdateCursor() {
        if (!m_pointer || m_pointerEnterSerial == 0) {
            return;
        }

        if (m_cursorLocked || !m_cursorVisible) {
            wl_pointer_set_cursor(m_pointer, m_pointerEnterSerial, nullptr, 0, 0);
            return;
        }

        const int32_t cursorScale = (m_bufferScale + SCALE_UNIT - 1) / SCALE_UNIT;
        if (m_shm && (!m_cursorTheme || m_cursorScale != cursorScale)) {
            if (m_cursorTheme) {
                wl_cursor_theme_destroy(m_cursorTheme);
            }
            m_cursorTheme = wl_cursor_theme_load(nullptr, 24 * cursorScale, m_shm);
            m_cursorScale = cursorScale;
        }
        if (!m_cursorTheme || !m_cursorSurface) {
            return;
        }

        wl_cursor* pCursor = wl_cursor_theme_get_cursor(m_cursorTheme, "left_ptr");
        if (!pCursor || pCursor->image_count == 0) {
            return;
        }

        wl_cursor_image* pImage = pCursor->images[0];
        wl_buffer* pBuffer = wl_cursor_image_get_buffer(pImage);
        wl_surface_set_buffer_scale(m_cursorSurface, cursorScale);
        wl_surface_attach(m_cursorSurface, pBuffer, 0, 0);
        wl_surface_damage(m_cursorSurface, 0, 0, pImage->width, pImage->height);
        wl_surface_commit(m_cursorSurface);
        wl_pointer_set_cursor(
            m_pointer, m_pointerEnterSerial, m_cursorSurface, static_cast<int32_t>(pImage->hotspot_x) / cursorScale,
            static_cast<int32_t>(pImage->hotspot_y) / cursorScale
        );
    }

    void WaylandWindow::SetCursorVisibleNative(bool isVisible) {
        m_cursorVisible = isVisible;
        UpdateCursor();
    }

    void WaylandWindow::SetFocused(bool focused) {
        if (m_isFocused == focused) {
            return;
        }

        m_isFocused = focused;
        if (focused) {
            RegisterPlatformCallbacks();
        }
        else {
            SR_PLATFORM_NS::SetOverriddenKeyboardState(SR_PLATFORM_NS::KeyboardState());
            if (auto&& mouseState = SR_PLATFORM_NS::GetOverriddenMouseState()) {
                for (uint32_t i = 0; i < SR_PLATFORM_NS::MouseState::COUNT; ++i) {
                    mouseState->buttonStates[i] = false;
                }
                SR_PLATFORM_NS::SetOverriddenMouseState(mouseState);
            }
            if (m_cursorLocked) {
                UnlockPointer();
            }
        }

        if (m_focusCallback) {
            m_focusCallback(this, focused);
        }
    }

    void WaylandWindow::RequestClose() {
        if (m_isClosed) {
            return;
        }

        m_isClosed = true;
        m_isValid = false;
        if (m_closeCallback) {
            m_closeCallback(this);
        }
    }

    void WaylandWindow::ShowWindowNative(void* pHandle, SR_PLATFORM_NS::ShowWindowActionType action) {
        if (pHandle != m_surface) {
            return;
        }

        switch (action) {
            case SR_PLATFORM_NS::ShowWindowActionType::Show:
                break;
            case SR_PLATFORM_NS::ShowWindowActionType::Hide:
                SR_WARN("WaylandWindow::ShowWindowNative() : hiding a mapped xdg-toplevel is not supported!");
                break;
            case SR_PLATFORM_NS::ShowWindowActionType::Minimize:
                Collapse();
                break;
            case SR_PLATFORM_NS::ShowWindowActionType::Maximize:
                Maximize();
                break;
            case SR_PLATFORM_NS::ShowWindowActionType::Restore:
                Restore();
                break;
            default:
                SR_WARN("WaylandWindow::ShowWindowNative() : unknown action!");
                break;
        }
    }

    void WaylandWindow::DestroyClipboardSource() {
        if (m_clipboard && m_clipboard->pSource) {
            wl_data_source_destroy(m_clipboard->pSource);
            m_clipboard->pSource = nullptr;
        }
        if (m_clipboard) {
            m_clipboard->ownsSelection = false;
        }
    }

    void WaylandWindow::SetClipboardData(const SR_UTILS_NS::String& text, const SR_UTILS_NS::String& uriList) {
        if (!m_clipboard || !m_clipboard->pManager || !m_clipboard->pDevice) {
            SR_WARN("WaylandWindow::SetClipboardData() : clipboard is unavailable!");
            return;
        }

        DestroyClipboardSource();
        m_clipboard->text = text;
        m_clipboard->uriList = uriList;

        if (text.empty() && uriList.empty()) {
            ClearClipboardNative();
            return;
        }

        m_clipboard->pSource = wl_data_device_manager_create_data_source(m_clipboard->pManager);
        if (!m_clipboard->pSource) {
            SR_ERROR("WaylandWindow::SetClipboardData() : failed to create data source!");
            return;
        }

        wl_data_source_add_listener(m_clipboard->pSource, &Details::dataSourceListener, m_clipboard.Get());
        if (!text.empty()) {
            wl_data_source_offer(m_clipboard->pSource, "text/plain;charset=utf-8");
            wl_data_source_offer(m_clipboard->pSource, "text/plain");
            wl_data_source_offer(m_clipboard->pSource, "UTF8_STRING");
        }
        if (!uriList.empty()) {
            wl_data_source_offer(m_clipboard->pSource, "text/uri-list");
        }

        const uint32_t serial = m_inputSerial != 0 ? m_inputSerial : m_pointerEnterSerial;
        wl_data_device_set_selection(m_clipboard->pDevice, m_clipboard->pSource, serial);
        m_clipboard->ownsSelection = true;
        wl_display_flush(m_display);
    }

    void WaylandWindow::TextToClipboardNative(const SR_UTILS_NS::String& text) {
        SetClipboardData(text, {});
    }

    SR_UTILS_NS::String WaylandWindow::GetClipboardTextNative() {
        if (m_clipboard && m_clipboard->ownsSelection) {
            return m_clipboard->text;
        }

        if (Details::OfferSupports(m_clipboard ? m_clipboard->pSelectionOffer.Get() : nullptr, "text/plain;charset=utf-8")) {
            return ReadClipboardData("text/plain;charset=utf-8");
        }
        if (Details::OfferSupports(m_clipboard ? m_clipboard->pSelectionOffer.Get() : nullptr, "text/plain")) {
            return ReadClipboardData("text/plain");
        }
        if (Details::OfferSupports(m_clipboard ? m_clipboard->pSelectionOffer.Get() : nullptr, "UTF8_STRING")) {
            return ReadClipboardData("UTF8_STRING");
        }
        return {};
    }

    void WaylandWindow::ClearClipboardNative() {
        if (m_clipboard && m_clipboard->pDevice) {
            const uint32_t serial = m_inputSerial != 0 ? m_inputSerial : m_pointerEnterSerial;
            wl_data_device_set_selection(m_clipboard->pDevice, nullptr, serial);
        }
        DestroyClipboardSource();
        if (m_clipboard) {
            m_clipboard->text.clear();
            m_clipboard->uriList.clear();
            Details::DestroyOffer(m_clipboard->pSelectionOffer);
        }
        if (m_display) {
            wl_display_flush(m_display);
        }
    }

    void WaylandWindow::CopyFilesToClipboardNative(const SR_UTILS_NS::Vector<SR_UTILS_NS::Path>& paths) {
        SR_UTILS_NS::String uriList;
        for (auto&& path : paths) {
            auto&& uri = Details::EncodeFileUri(path);
            if (!uri.empty()) {
                uriList += uri;
                uriList += "\r\n";
            }
        }
        SetClipboardData(uriList, uriList);
    }

    SR_UTILS_NS::String WaylandWindow::ReadClipboardData(SR_UTILS_NS::StringView mimeType) {
        if (!m_clipboard || !m_clipboard->pSelectionOffer || !m_display) {
            return {};
        }
        if (m_clipboard->ownsSelection) {
            return mimeType == "text/uri-list" ? m_clipboard->uriList : m_clipboard->text;
        }
        if (!Details::OfferSupports(m_clipboard->pSelectionOffer.Get(), mimeType)) {
            return {};
        }

        int32_t descriptors[2] = {-1, -1};
        if (pipe(descriptors) != 0) {
            SR_ERROR("WaylandWindow::ReadClipboardData() : failed to create pipe. Error: {}", Details::GetErrnoDescription(errno));
            return {};
        }

        fcntl(descriptors[0], F_SETFD, FD_CLOEXEC);
        fcntl(descriptors[1], F_SETFD, FD_CLOEXEC);
        const int32_t readFlags = fcntl(descriptors[0], F_GETFL, 0);
        if (readFlags >= 0) {
            fcntl(descriptors[0], F_SETFL, readFlags | O_NONBLOCK);
        }

        const SR_UTILS_NS::String mimeString(mimeType);
        wl_data_offer_receive(m_clipboard->pSelectionOffer->pOffer, mimeString.c_str(), descriptors[1]);
        wl_display_flush(m_display);
        close(descriptors[1]);
        descriptors[1] = -1;

        SR_UTILS_NS::String result;
        bool complete = false;
        bool failed = false;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        const int32_t displayFd = wl_display_get_fd(m_display);

        while (!complete && !failed && std::chrono::steady_clock::now() < deadline) {
            char buffer[4096];
            while (true) {
                const ssize_t count = read(descriptors[0], buffer, sizeof(buffer));
                if (count > 0) {
                    result.append(buffer, count);
                    continue;
                }
                if (count == 0) {
                    complete = true;
                    break;
                }
                if (errno == EINTR) {
                    continue;
                }
                if (errno != EAGAIN && errno != EWOULDBLOCK) {
                    failed = true;
                    break;
                }
                break;
            }

            if (complete || failed) {
                break;
            }

            pollfd pollDescriptors[2] = {
                {.fd = descriptors[0], .events = POLLIN, .revents = 0},
                {.fd = displayFd, .events = POLLIN, .revents = 0}
            };
            const int32_t pollResult = poll(pollDescriptors, 2, 100);
            if (pollResult < 0 && errno != EINTR) {
                failed = true;
                break;
            }
            if (pollResult <= 0 || !(pollDescriptors[1].revents & POLLIN)) {
                continue;
            }

            if (wl_display_prepare_read(m_display) == 0) {
                if (wl_display_read_events(m_display) < 0) {
                    failed = true;
                    break;
                }
            }
        }

        close(descriptors[0]);
        if (!complete || failed) {
            SR_WARN("WaylandWindow::ReadClipboardData() : clipboard transfer did not complete!");
            result.clear();
        }

        /// Selection events queued during the transfer are safe to dispatch after the offer is no longer used.
        wl_display_dispatch_pending(m_display);
        return result;
    }

    void WaylandWindow::PasteFilesFromClipboardNative(const SR_UTILS_NS::Path& destination) {
        auto&& data = m_clipboard && m_clipboard->ownsSelection ? m_clipboard->uriList : ReadClipboardData("text/uri-list");
        auto&& paths = Details::DecodeUriList(data);
        for (auto&& source : paths) {
            const auto target = destination.Concat(source.GetBaseNameAndExt());
            const auto sourceView = source.ToStringView();
            const auto targetView = target.ToStringView();
            const bool nested = source.IsDir() && targetView.starts_with(sourceView) && targetView.size() > sourceView.size() &&
                targetView[sourceView.size()] == '/';
            if (target == source || nested) {
                SR_ERROR("WaylandWindow::PasteFilesFromClipboardNative() : cannot paste a file into itself: {}", source);
                continue;
            }
            if (!source.Copy(target)) {
                SR_ERROR("WaylandWindow::PasteFilesFromClipboardNative() : failed to paste {} to {}", source, target);
            }
        }
    }

    void WaylandWindow::LockPointer() {
        SR_TRACY_ZONE;

        if (!m_pointerConstraints || !m_relativePointerManager || !m_pointer) {
            SR_ERROR("WaylandWindow::LockPointer() : missing pointer constraints or relative pointer manager!");
            return;
        }

        m_relativePointer = zwp_relative_pointer_manager_v1_get_relative_pointer(m_relativePointerManager, m_pointer);
        zwp_relative_pointer_v1_add_listener(m_relativePointer, &Details::relative_pointer_listener, this);

        m_lockedPointer = zwp_pointer_constraints_v1_lock_pointer(
            m_pointerConstraints, m_surface, m_pointer, NULL, ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT
        );
        zwp_locked_pointer_v1_add_listener(m_lockedPointer, &Details::locked_pointer_listener, this);

        m_cursorLocked = true;
        SR_PLATFORM_NS::SetCursorLockActive(true);
        UpdateCursor();

        SR_LOG("WaylandWindow::LockPointer() : pointer locked");
    }

    void WaylandWindow::UnlockPointer() {
        SR_TRACY_ZONE;

        if (m_relativePointer) {
            zwp_relative_pointer_v1_destroy(m_relativePointer);
            m_relativePointer = nullptr;
        }

        if (m_lockedPointer) {
            zwp_locked_pointer_v1_destroy(m_lockedPointer);
            m_lockedPointer = nullptr;
        }

        m_cursorLocked = false;
        SR_PLATFORM_NS::SetCursorLockActive(false);
        SR_PLATFORM_NS::ConsumeAccumulatedMouseDelta(); /// discard stale deltas
        UpdateCursor();

        SR_LOG("WaylandWindow::UnlockPointer() : pointer unlocked");
    }

    SR_MATH_NS::FVector2 WaylandWindow::PointerToClientPosition(const SR_MATH_NS::FVector2& position) const {
        SR_MATH_NS::FVector2 clientPosition = position;

        /// Над рамкой CSD указатель приходит в координатах поверхности декораций, смещаем в координаты клиента
        if (m_useClientDecorations && m_pointerSurface == m_surface) {
            clientPosition.x -= static_cast<float_t>(DECORATIONS_BAR_SIZE);
            clientPosition.y -= static_cast<float_t>(DECORATIONS_TOPBAR_SIZE);
        }

        const float_t scale = GetScale();

        return SR_MATH_NS::FVector2(clientPosition.x * scale, clientPosition.y * scale);
    }

    void WaylandWindow::Maximize() {
        if (!m_xdgToplevel) {
            return;
        }

        xdg_toplevel_set_maximized(m_xdgToplevel);
        wl_display_flush(m_display);
    }

    void WaylandWindow::Restore() {
        if (!m_xdgToplevel) {
            return;
        }

        if (m_isFullScreen) {
            xdg_toplevel_unset_fullscreen(m_xdgToplevel);
        }

        xdg_toplevel_unset_maximized(m_xdgToplevel);
        wl_display_flush(m_display);
    }

    void WaylandWindow::Collapse() {
        if (!m_xdgToplevel) {
            return;
        }

        xdg_toplevel_set_minimized(m_xdgToplevel);
        wl_display_flush(m_display);
    }

    void WaylandWindow::SetFullScreen(bool value) {
        if (!m_xdgToplevel) {
            return;
        }

        /// Реальное состояние придет в xdg_toplevel.configure
        if (value) {
            xdg_toplevel_set_fullscreen(m_xdgToplevel, nullptr);
        }
        else {
            xdg_toplevel_unset_fullscreen(m_xdgToplevel);
        }

        wl_display_flush(m_display);
    }

    void WaylandWindow::PollEvents() {
        SR_TRACY_ZONE;

        Super::PollEvents();

        if (!DoWaylandPollEvents()) {
            return;
        }

        /// Synchronize cursor lock state with InputSystem
        const bool shouldLock = m_isFocused && SR_UTILS_NS::Input::Instance().IsCursorLocked();
        if (shouldLock && !m_cursorLocked) {
            LockPointer();
        } else if (!shouldLock && m_cursorLocked) {
            UnlockPointer();
        }

        /// Размер из configure - логический (вместе с CSD), размер свопчейна - логический * масштаб буфера
        const bool hasNewSize = m_pendingSize && !m_pendingSize->HasZero() && !m_pendingSize->HasNegative() &&
                                m_lastSize != *m_pendingSize;
        if (hasNewSize) {
            m_lastSize = *m_pendingSize;
        }
        m_pendingSize.reset();

        const bool hasNewScale = m_scale != m_bufferScale;
        if (!hasNewSize && !hasNewScale) {
            return;
        }

        /// Композитор не задавал размер (0x0 в configure), сохраняем текущий логический размер окна
        if (m_lastSize.HasZero()) {
            m_lastSize = SR_MATH_NS::IVector2(m_compositeWidth, m_compositeHeight);
        }

        const int32_t clientWidth = m_useClientDecorations ? m_lastSize.x - DECORATIONS_BAR_SIZE * 2 : m_lastSize.x;
        const int32_t clientHeight =
            m_useClientDecorations ? m_lastSize.y - DECORATIONS_TOPBAR_SIZE - DECORATIONS_BAR_SIZE : m_lastSize.y;
        if (clientWidth <= 0 || clientHeight <= 0) {
            return;
        }

        m_bufferScale = m_scale;

        InternalSetWindowSize(clientWidth, clientHeight);

        if (m_useClientDecorations) {
            ApplySurfaceScale(m_surface, m_viewport, m_compositeWidth, m_compositeHeight);
            ResizeSurfaceBuffer(&m_surfaceBuffer, m_surface);
            wl_surface_damage(m_surface, 0, 0, m_compositeWidth, m_compositeHeight);
            wl_surface_commit(m_surface);
        }

        /// Масштаб поверхности рендера применится вместе с ближайшим present свопчейна
        ApplySurfaceScale(
            GetRenderSurface(), m_useClientDecorations ? m_clientViewport : m_viewport, clientWidth, clientHeight
        );

        if (hasNewScale) {
            UpdateCursor();
        }
        wl_display_flush(m_display);

        if (m_resizeCallback) {
            m_resizeCallback(this, m_internalWidth, m_internalHeight);
        }
    }

    /// Vulkan swapchains may outlive Close(), so native surfaces are released with the window object.
    WaylandWindow::~WaylandWindow() {
        Close();
        DestroyNativeResources();
    }

    void WaylandWindow::Close() {
        if (!m_isClosed) {
            SR_LOG("WaylandWindow::Close() : closing window...");
        }

        SR_PLATFORM_NS::ResetWaylandPlatformCallbacks(this);
        if (m_cursorLocked) {
            UnlockPointer();
        }
        Super::Close();

        if (m_thread && m_thread->Joinable()) {
            m_thread->Join();
            m_thread->Free();
        }
    }

    void WaylandWindow::DestroyNativeResources() {
        if (!m_display) {
            return;
        }

        SR_LOG("WaylandWindow::DestroyNativeResources() : destroying Wayland resources...");

        DestroyClipboardSource();
        if (m_clipboard) {
            Details::DestroyOffer(m_clipboard->pPendingOffer);
            Details::DestroyOffer(m_clipboard->pSelectionOffer);
            if (m_clipboard->pDevice) {
                wl_data_device_destroy(m_clipboard->pDevice);
                m_clipboard->pDevice = nullptr;
            }
            if (m_clipboard->pManager) {
                wl_data_device_manager_destroy(m_clipboard->pManager);
                m_clipboard->pManager = nullptr;
            }
            m_clipboard.Reset();
        }

        if (m_keyboard) {
            wl_keyboard_destroy(m_keyboard);
            m_keyboard = nullptr;
        }
        if (m_pointer) {
            wl_pointer_destroy(m_pointer);
            m_pointer = nullptr;
        }
        if (m_seat) {
            wl_seat_destroy(m_seat);
            m_seat = nullptr;
        }

        if (m_fractionalScale) {
            wp_fractional_scale_v1_destroy(m_fractionalScale);
            m_fractionalScale = nullptr;
        }

        if (m_pointerConstraints) {
            zwp_pointer_constraints_v1_destroy(m_pointerConstraints);
            m_pointerConstraints = nullptr;
        }

        if (m_relativePointerManager) {
            zwp_relative_pointer_manager_v1_destroy(m_relativePointerManager);
            m_relativePointerManager = nullptr;
        }

        if (m_pXkbState) {
            xkb_state_unref(m_pXkbState);
            m_pXkbState = nullptr;
        }

        if (m_pXkbKeymap) {
            xkb_keymap_unref(m_pXkbKeymap);
            m_pXkbKeymap = nullptr;
        }

        if (m_xkbContext) {
            xkb_context_unref(m_xkbContext);
            m_xkbContext = nullptr;
        }

        for (auto&& pBuffer : { &m_clientSurfaceBuffer, &m_surfaceBuffer }) {
            if (pBuffer->buffer) {
                wl_buffer_destroy(pBuffer->buffer);
                pBuffer->buffer = nullptr;
            }
            if (pBuffer->pool) {
                wl_shm_pool_destroy(pBuffer->pool);
                pBuffer->pool = nullptr;
            }
            if (pBuffer->pixels && pBuffer->pixels != MAP_FAILED && pBuffer->poolCapacity > 0) {
                munmap(pBuffer->pixels, pBuffer->poolCapacity);
            }
            pBuffer->pixels = nullptr;
            if (pBuffer->fd >= 0) {
                close(pBuffer->fd);
                pBuffer->fd = -1;
            }
        }

        if (m_decoration) {
            zxdg_toplevel_decoration_v1_destroy(m_decoration);
            m_decoration = nullptr;
        }

        if (m_xdgToplevel) {
            xdg_toplevel_destroy(m_xdgToplevel);
            m_xdgToplevel = nullptr;
        }
        if (m_xdgSurface) {
            xdg_surface_destroy(m_xdgSurface);
            m_xdgSurface = nullptr;
        }

        for (auto&& ppViewport : { &m_clientViewport, &m_viewport }) {
            if (*ppViewport) {
                wp_viewport_destroy(*ppViewport);
                *ppViewport = nullptr;
            }
        }

        if (m_clientSubSurface) {
            wl_subsurface_destroy(m_clientSubSurface);
            m_clientSubSurface = nullptr;
        }
        if (m_clientSurface) {
            wl_surface_destroy(m_clientSurface);
            m_clientSurface = nullptr;
        }
        if (m_surface) {
            wl_surface_destroy(m_surface);
            m_surface = nullptr;
        }
        if (m_cursorSurface) {
            wl_surface_destroy(m_cursorSurface);
            m_cursorSurface = nullptr;
        }
        if (m_cursorTheme) {
            wl_cursor_theme_destroy(m_cursorTheme);
            m_cursorTheme = nullptr;
        }
        for (auto&& output : m_outputs) {
            if (output.output) {
                wl_output_destroy(output.output);
            }
        }
        m_outputs.clear();
        m_enteredOutputs.clear();

        if (m_decorationManager) {
            zxdg_decoration_manager_v1_destroy(m_decorationManager);
            m_decorationManager = nullptr;
        }
        if (m_fractionalScaleManager) {
            wp_fractional_scale_manager_v1_destroy(m_fractionalScaleManager);
            m_fractionalScaleManager = nullptr;
        }
        if (m_viewporter) {
            wp_viewporter_destroy(m_viewporter);
            m_viewporter = nullptr;
        }
        if (m_xdgWMBase) {
            xdg_wm_base_destroy(m_xdgWMBase);
            m_xdgWMBase = nullptr;
        }
        if (m_registry) {
            wl_registry_destroy(m_registry);
            m_registry = nullptr;
        }
        if (m_subCompositor) {
            wl_subcompositor_destroy(m_subCompositor);
            m_subCompositor = nullptr;
        }
        if (m_compositor) {
            wl_compositor_destroy(m_compositor);
            m_compositor = nullptr;
        }
        if (m_shm) {
            wl_shm_destroy(m_shm);
            m_shm = nullptr;
        }
        if (m_display) {
            wl_display_disconnect(m_display);
            m_display = nullptr;
        }

        SR_LOG("WaylandWindow::DestroyNativeResources() : window resources released.");
    }
} // namespace SR_GRAPH_NS

#endif
