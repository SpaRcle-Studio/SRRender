//
// Created by Monika on 22.12.2026.
//

#include <Graphics/Pipeline/FidelityFXLibrary.h>

#include <Utils/FileSystem/VFS.h>
#include <Utils/Game/SaveStorage.h>
#include <Utils/Network/IHTTPClient.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Resources/ResourceManager.h>

namespace SR_GRAPH_NS {
#ifdef SR_RENDER_USE_FIDELITYFX
    struct FidelityFXLibraryFile {
        SR_UTILS_NS::StringView name;
        uint64_t size;
        SR_UTILS_NS::StringView sha256;
    };

    /// Размеры и хеши относятся к файлам этого коммита (тег v2.4.0)
    static constexpr SR_UTILS_NS::StringView FIDELITY_FX_SDK_VERSION = "2.4.0";
    static constexpr SR_UTILS_NS::StringView FIDELITY_FX_URL =
        "https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/7539ae8b6568ad29ed78a753404351daf3b5cca7/Kits/FidelityFX/signedbin/";

    /// Лоадер ищет DLL эффекта в своей папке, поэтому обе лежат рядом
    static constexpr FidelityFXLibraryFile FIDELITY_FX_LOADER_FILE = {
        "amd_fidelityfx_loader_vk.dll", 39184, "38a56a01fb3565c0757d9f5c1e4e69de4b65e5f2e5769b323b200dc1f142bab9"
    };
    static constexpr FidelityFXLibraryFile FIDELITY_FX_UPSCALER_FILE = {
        "amd_fidelityfx_upscaler_vk.dll", 36135696, "4a7e895af6e0b615d40a84d59eb8c2b1054ad91cdd0c739567940270d51bdab7"
    };

    static bool IsCachedFileValid(const SR_UTILS_NS::Path& path, const FidelityFXLibraryFile& file) {
        auto&& vfs = SR_UTILS_NS::VFS::Instance();
        if (!vfs.IsFileExists(path.ToStringView())) {
            return false;
        }
        auto&& handle = vfs.OpenFile(path, SR_UTILS_NS::FileMode::Read);
        return handle && handle.GetSize() == file.size;
    }

    static bool DownloadFile(const SR_UTILS_NS::Path& path, const FidelityFXLibraryFile& file, const std::atomic<bool>& cancel) {
        SR_TRACY_ZONE;

        SR_UTILS_NS::RawPointerHolder<SR_NETWORK_NS::IHTTPClient> pClient = SR_NETWORK_NS::CreateHTTPClient();
        if (!pClient) {
            SR_ERROR("FidelityFXLibrary::DownloadFile() : failed to create HTTP client!");
            return false;
        }

        SR_NETWORK_NS::HTTPRequest request {
            .method = SR_NETWORK_NS::HTTPMethod::GET,
            .url = SR_UTILS_NS::String(FIDELITY_FX_URL) + file.name,
            .headers = {
                { "User-Agent", SR_PLATFORM_NS::GetApplicationName() }
            }
        };

        SR_INFO("FidelityFXLibrary::DownloadFile() : downloading \"{}\" ({} bytes)...\n\tURL: {}", file.name, file.size, request.url);

        SR_UTILS_NS::String data;
        data.reserve(static_cast<SR_UTILS_NS::SizeType>(file.size));

        SR_NETWORK_NS::HTTPResponse response;
        const bool success = pClient->Send(request, response, [&data, &file, &cancel](std::span<const std::byte> chunk) {
            if (cancel.load(std::memory_order_relaxed) || data.size() + chunk.size() > file.size) {
                return false;
            }
            data.append(reinterpret_cast<const char*>(chunk.data()), static_cast<SR_UTILS_NS::SizeType>(chunk.size()));
            return true;
        });

        if (!success || response.statusCode != 200 || data.size() != file.size) {
            SR_ERROR("FidelityFXLibrary::DownloadFile() : failed to download \"{}\"! Status code: {}, size: {}", file.name, response.statusCode, data.size());
            return false;
        }

        if (SR_UTILS_NS::SaveStorage::Digest(data.ToStringView()) != file.sha256) {
            SR_ERROR("FidelityFXLibrary::DownloadFile() : SHA-256 of \"{}\" does not match!", file.name);
            return false;
        }

        if (!SR_UTILS_NS::VFS::Instance().WriteFileAtomic(path.ToStringView(), data.ToStringView())) {
            SR_ERROR("FidelityFXLibrary::DownloadFile() : failed to write \"{}\"!", path);
            return false;
        }

        return true;
    }
#endif

    bool FidelityFXLibrary::IsCompiled() noexcept {
    #ifdef SR_RENDER_USE_FIDELITYFX
        return true;
    #else
        return false;
    #endif
    }

    bool FidelityFXLibrary::IsActive(const ActiveGraphicsSettings& settings, const CameraRenderParameters* pCameraParams) const noexcept {
        if (settings.GetEffectiveAntiAliasing() != AntiAliasing::FSR) {
            return false;
        }

        const bool isMultisamplingDisabled = pCameraParams && pCameraParams->multisampling && !pCameraParams->multisampling.value();
        if (settings.GetEffectiveMSAA() > 1 && !isMultisamplingDisabled) {
            return false;
        }

        return IsReady();
    }

    UpscalerState FidelityFXLibrary::GetUpscalerState() const noexcept {
        if (!IsCompiled()) {
            return UpscalerState::Unavailable;
        }

        switch (GetState()) {
            case State::Idle: return UpscalerState::Idle;
            case State::Loading: return UpscalerState::Loading;
            case State::Ready: return UpscalerState::Ready;
            default:
                return UpscalerState::Unavailable;
        }
    }

    SR_UTILS_NS::String FidelityFXLibrary::GetActiveVersionName() const {
        std::lock_guard lock(m_versionMutex);
        return m_activeVersionName;
    }

    void FidelityFXLibrary::SetActiveVersionName(SR_UTILS_NS::StringView name) {
        std::lock_guard lock(m_versionMutex);
        m_activeVersionName = name;
    }

    void FidelityFXLibrary::Request() {
    #ifdef SR_RENDER_USE_FIDELITYFX
        State expected = State::Idle;
        if (!m_state.compare_exchange_strong(expected, State::Loading)) {
            return;
        }

        if (!SR_HTYPES_NS::Thread::Factory::Instance().Create(m_pThread, "FidelityFX loader", [this]() {
            const bool loaded = Load();
            m_state.store(loaded ? State::Ready : State::Failed, std::memory_order_release);
            m_loadFinished.store(true, std::memory_order_release);
            return false;
        })) {
            SR_ERROR("FidelityFXLibrary::Request() : failed to create loader thread!");
            m_state.store(State::Failed, std::memory_order_release);
            m_loadFinished.store(true, std::memory_order_release);
        }
    #endif
    }

    bool FidelityFXLibrary::ConsumeLoadFinished() {
        if (!m_loadFinished.exchange(false, std::memory_order_acq_rel)) {
            return false;
        }
        JoinThread();
        return true;
    }

    void FidelityFXLibrary::MarkUnsupported(SR_UTILS_NS::StringView reason) {
        State expected = State::Ready;
        if (!m_state.compare_exchange_strong(expected, State::Failed)) {
            return;
        }

        SR_WARN("FidelityFXLibrary::MarkUnsupported() : FSR is disabled until restart, TAA is used instead. Reason: {}", reason);
        m_loadFinished.store(true, std::memory_order_release);
    }

    void FidelityFXLibrary::OnSingletonDestroy() {
        m_cancel.store(true, std::memory_order_relaxed);
        JoinThread();
        Singleton::OnSingletonDestroy();
    }

    void FidelityFXLibrary::JoinThread() {
        if (m_pThread) {
            m_pThread->Join();
            m_pThread->Free();
            m_pThread = nullptr;
        }
    }

    bool FidelityFXLibrary::Load() {
        SR_TRACY_ZONE;

    #ifdef SR_RENDER_USE_FIDELITYFX
        const SR_UTILS_NS::Path folder = CoreResLoader::GetCachePath().Concat("FidelityFX").Concat(FIDELITY_FX_SDK_VERSION);
        if (!SR_UTILS_NS::VFS::Instance().CreateDirectories(folder.ToStringView())) {
            SR_ERROR("FidelityFXLibrary::Load() : failed to create folder \"{}\"!", folder);
            return false;
        }

        constexpr std::array files = { FIDELITY_FX_LOADER_FILE, FIDELITY_FX_UPSCALER_FILE };
        for (auto&& file : files) {
            const SR_UTILS_NS::Path path = folder.Concat(file.name);
            if (IsCachedFileValid(path, file)) {
                continue;
            }
            if (!DownloadFile(path, file, m_cancel)) {
                return false;
            }
        }

        SR_UTILS_NS::Path loaderPath = folder.Concat(FIDELITY_FX_LOADER_FILE.name);
        if (!SR_UTILS_NS::VFS::Instance().ResolvePath(loaderPath, SR_UTILS_NS::FileMode::Read)) {
            SR_ERROR("FidelityFXLibrary::Load() : failed to resolve \"{}\"!", loaderPath);
            return false;
        }

        m_pModule = SR_PLATFORM_NS::LoadLibraryModule(loaderPath);
        if (!m_pModule) {
            return false;
        }

        m_functions.pCreateContext = SR_PLATFORM_NS::GetLibraryFunctionAddress(m_pModule, "ffxCreateContext");
        m_functions.pDestroyContext = SR_PLATFORM_NS::GetLibraryFunctionAddress(m_pModule, "ffxDestroyContext");
        m_functions.pConfigure = SR_PLATFORM_NS::GetLibraryFunctionAddress(m_pModule, "ffxConfigure");
        m_functions.pQuery = SR_PLATFORM_NS::GetLibraryFunctionAddress(m_pModule, "ffxQuery");
        m_functions.pDispatch = SR_PLATFORM_NS::GetLibraryFunctionAddress(m_pModule, "ffxDispatch");

        if (!m_functions.pCreateContext || !m_functions.pDestroyContext || !m_functions.pConfigure || !m_functions.pQuery || !m_functions.pDispatch) {
            SR_ERROR("FidelityFXLibrary::Load() : the loader does not export ffx-api functions!");
            m_functions = Functions();
            return false;
        }

        SR_INFO("FidelityFXLibrary::Load() : AMD FidelityFX SDK {} is loaded from \"{}\"", FIDELITY_FX_SDK_VERSION, folder);
        return true;
    #else
        return false;
    #endif
    }
}
