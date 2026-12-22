cmake_minimum_required(VERSION 3.16)

if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND NOT MSVC AND NOT ANDROID_NDK)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -stdlib=libc++ -std=c++20")
endif()

project(Graphics)

SR_COMMON_GENERATE_BUILD_SOURCES(${PROJECT_SOURCE_DIR})
SR_COMMON_GET_SOURCES(Graphics)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)

set(BUILD_SHARED_LIBS OFF)

set(FT_CONFIG_OPTION_USE_ZLIdB OFF)
set(FT_DISABLE_HARFBUZZ ON)

option(SR_GRAPHICS_DLL_EXPORTS "" ON)
option(SR_RENDER_USE_GLSL_LANG_LIB "" ON)
option(SR_RENDER_USE_NATIVE_WEBGPU "" OFF)
option(SR_RENDER_USE_EELY "" OFF)
option(SR_RENDER_USE_LIBSPNG "" OFF)

option(SR_RENDER_USE_MSDFGEN "" ON)
option(SR_RENDER_USE_HARFBUZZ "Enable OpenType GPOS kerning" ON)
option(SR_RENDER_USE_FIDELITYFX "AMD FSR upscaler through ffx-api (Windows, Vulkan); AMD signed DLLs are downloaded on first use" ON)

SRUseAssimpIfPossible(Graphics)


if (SR_RENDER_USE_VULKAN)
    message(STATUS "[SpaRcle Engine] Graphics will be using Vulkan SDK: $ENV{VULKAN_SDK}")
    find_package(Vulkan REQUIRED)
endif()

if (SR_RENDER_GLFW)
    message("[SpaRcle Engine] GLFW will be used as rendering backend")
    add_compile_definitions(SR_RENDER_GLFW)
    set(SR_RENDER_GLFW ON)

    if (SR_HOST_SYSTEM_UNIX)
        #set(GLFW_BUILD_WAYLAND ON)
        set(GLFW_BUILD_X11 ON)
    endif()

    add_subdirectory(libs/glfw)
    include_directories(libs/glfw/include)
endif()

if (SR_RENDER_USE_VULKAN)
    message(STATUS "[SpaRcle Engine] EvoVulkan will be used")
    add_subdirectory(libs/EvoVulkan)
endif()

if (ANDROID_NDK)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wno-unused-function -Wunused-function -Wno-comment -Wunused-variable")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wno-unused-function -Wunused-function -Wno-comment -Wunused-variable")
endif()

include(cmake/freetype.cmake)
add_definitions(-DSR_USE_FREETYPE)

if (SR_RENDER_GLFW)
    add_compile_definitions(SR_RENDER_GLFW)
endif()

if (SR_GRAPHICS_STATIC_LIBRARY)
    add_library(Graphics STATIC ${Graphics_SOURCES})

    if (CYGWIN AND SR_RENDER_USE_VULKAN)
        target_link_libraries(Graphics "$ENV{VULKAN_SDK}/Lib/vulkan-1.lib")
    else()

    endif()
else()
    add_library(Graphics SHARED ${Graphics_SOURCES})
    add_library(Graphics::lib ALIAS Graphics)

    if (MINGW AND SR_RENDER_USE_VULKAN)
        target_link_libraries(Graphics PUBLIC ${Vulkan_LIBRARY} Dwmapi.lib)
    else()
        if (ANDROID_NDK)

        else()
            if (SR_RENDER_USE_VULKAN)
                target_link_libraries(Graphics PUBLIC ${Vulkan_LIBRARY})
            endif()
        endif()
    endif()

    if (UNIX)
        target_compile_options(Graphics PRIVATE -fPIC)
    endif()

    SR_COPY_SHARED_MODULE_TO_EXECUTABLE_FOLDER(Graphics)
endif()

target_link_libraries(Graphics PUBLIC Utils)

SR_COPY_STATIC_LIBRARY_TO_LIBRARY_FOLDER(Graphics)

target_link_libraries(Graphics PUBLIC freetype)

if (SR_RENDER_USE_HARFBUZZ)
    set(HB_BUILD_SUBSET OFF)
    set(HB_BUILD_UTILS OFF)
    set(HB_HAVE_GRAPHITE2 OFF)
    set(HB_HAVE_GLIB OFF)
    set(HB_HAVE_ICU OFF)
    set(HB_HAVE_GOBJECT OFF)
    set(HB_HAVE_INTROSPECTION OFF)
    set(HB_HAVE_CORETEXT OFF)
    set(HB_HAVE_UNISCRIBE OFF)
    set(HB_HAVE_GDI OFF)
    set(HB_HAVE_DIRECTWRITE OFF)
    set(SR_HARFBUZZ_SAVED_MODULE_PATH ${CMAKE_MODULE_PATH})
    list(PREPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake/harfbuzz)
    add_subdirectory(libs/harfbuzz)
    set(CMAKE_MODULE_PATH ${SR_HARFBUZZ_SAVED_MODULE_PATH})
    set_target_properties(harfbuzz PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_definitions(harfbuzz PRIVATE
        HB_NO_AAT
        HB_NO_BUFFER_SERIALIZE
        HB_NO_BUFFER_VERIFY
        HB_NO_COLOR
        HB_NO_DRAW
        HB_NO_FACE_COLLECT_UNICODES
        HB_NO_MATH
        HB_NO_META
        HB_NO_METRICS
        HB_NO_NAME
        HB_NO_OT_FONT_GLYPH_NAMES
        HB_NO_PAINT
        HB_NO_STYLE
    )
    target_link_libraries(Graphics PRIVATE harfbuzz)
    target_compile_definitions(Graphics PRIVATE SR_RENDER_USE_HARFBUZZ)
endif()

if (SR_RENDER_USE_LIBSPNG)
    message("[SpaRcle Engine] libspng will be used")
    set(SPNG_SHARED OFF)
    set(BUILD_EXAMPLES OFF)
    set(SPNG_ZLIB_CUSTOM_INCLUDE_DIRS ${SR_COMMON_ZLIB_INCLUDE_DIRS} CACHE STRING "" FORCE)
    add_subdirectory(libs/libspng)
    target_link_libraries(Graphics PUBLIC spng_static)
    target_include_directories(Graphics PUBLIC libs/libspng/spng)
    add_compile_definitions(SR_RENDER_USE_LIBSPNG)
    add_definitions(-DSR_RENDER_USE_LIBSPNG)
endif()

if (SR_RENDER_USE_MSDFGEN)
    target_compile_definitions(Graphics PUBLIC SR_RENDER_USE_MSDFGEN)

    SR_ADD_OPTIMIZED_SUBDIRECTORY(${CMAKE_CURRENT_SOURCE_DIR}/cmake/msdfgen ${CMAKE_CURRENT_BINARY_DIR}/msdfgen)

    target_link_libraries(Graphics PUBLIC msdfgen-core msdfgen-ext)
    target_include_directories(Graphics PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/libs)
endif()

if (SR_RENDER_USE_FIDELITYFX AND SR_RENDER_USE_VULKAN AND WIN32)
    message(STATUS "[SpaRcle Engine] AMD FSR (ffx-api) will be used")
    target_compile_definitions(Graphics PRIVATE SR_RENDER_USE_FIDELITYFX)
    target_include_directories(Graphics PRIVATE libs/FidelityFX)
endif()

SR_ADD_OPTIMIZED_SUBDIRECTORY(${CMAKE_CURRENT_SOURCE_DIR}/cmake/stb ${CMAKE_CURRENT_BINARY_DIR}/stb)
target_link_libraries(Graphics PRIVATE SRStb)

if (SR_EMSCRIPTEN)
    add_definitions(-DSR_RENDER_USE_WEBGPU)

    if (SR_RENDER_USE_NATIVE_WEBGPU)
        include(cmake/InstallWebGPU.cmake)
        target_include_directories(Graphics PUBLIC ${SR_RENDER_WEB_GPU_LIB_DIR}/include)

        if (SR_HOST_SYSTEM_WINDOWS)
            target_link_libraries(Graphics PUBLIC ${SR_RENDER_WEB_GPU_LIB_DIR}/lib/webgpu_dawn.lib)
        else()
            target_link_libraries(Graphics PUBLIC ${SR_RENDER_WEB_GPU_LIB_DIR}/lib/libwebgpu_dawn.a)
        endif()
    else()
        # included in Emscripten SDK, no need to link anything
    endif()
endif()

if (SR_GRAPHICS_DLL_EXPORTS)
    message(STATUS "[SpaRcle Engine] Graphics will be using DLL exports")
    target_compile_definitions(Graphics PRIVATE SR_GRAPHICS_DLL_EXPORTS)
endif()

if (SR_RENDER_USE_GLSL_LANG_LIB)
    message(STATUS "[SpaRcle Engine] Graphics will be using GLSL lang lib")
    target_compile_definitions(Graphics PUBLIC SR_RENDER_USE_GLSL_LANG_LIB)

    if (SR_USE_PCH)
        set(ENABLE_PCH OFF CACHE BOOL "" FORCE)
    endif()

    set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
    set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
    set(ENABLE_RTTI ON CACHE BOOL "" FORCE)
    set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
    set(ENABLE_GLSLANG_JS OFF CACHE BOOL "" FORCE)
    set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)

    SR_ADD_OPTIMIZED_SUBDIRECTORY(${CMAKE_CURRENT_SOURCE_DIR}/libs/glslang ${CMAKE_CURRENT_BINARY_DIR}/libs/glslang)
    target_link_libraries(Graphics PUBLIC glslang SPIRV)
    target_include_directories(Graphics PUBLIC libs/glslang/glslang/Public)
    target_include_directories(Graphics PUBLIC libs/glslang/SPIRV)
endif()

if (NOT ANDROID_NDK)
    if (UNIX AND NOT APPLE AND NOT SR_EMSCRIPTEN)
        target_include_directories(Graphics PUBLIC "${X11_xcb_keysyms_INCLUDE_PATH}")
        target_link_libraries(Graphics PUBLIC ${X11_xcb_keysyms_LIB})

        target_include_directories(Graphics PUBLIC "${X11_xcb_cursor_INCLUDE_PATH}")
        target_link_libraries(Graphics PUBLIC ${X11_xcb_cursor_LIB} xcb-cursor)

        target_include_directories(Graphics PUBLIC "${X11_xcb_xfixes_INCLUDE_PATH}")
        target_link_libraries(Graphics PUBLIC ${X11_xcb_xfixes_LIB})

        target_include_directories(Graphics PUBLIC "${X11_xcb_INCLUDE_PATH}")
        target_link_libraries(Graphics PUBLIC ${X11_xcb_LIB})

        target_include_directories(Graphics PUBLIC "${X11_xcb_randr_INCLUDE_PATH}")
        target_link_libraries(Graphics PUBLIC ${X11_xcb_randr_LIB})

        target_include_directories(Graphics PUBLIC ${X11_X11_xcb_INCLUDE_PATH})
        target_link_libraries(Graphics PUBLIC ${X11_X11_xcb_LIB})

        target_include_directories(Graphics PUBLIC ${X11_xcb_xkb_INCLUDE_PATH})
        target_link_libraries(Graphics PUBLIC ${X11_xcb_xkb_LIB})

        target_include_directories(Graphics PUBLIC ${X11_xcb_ewmh_INCLUDE_PATH})
        target_link_libraries(Graphics PUBLIC ${X11_xcb_ewmh_LIB} xcb-ewmh xcb-util)
    endif()
endif()

if (SR_COMMON_USE_NATIVE_WAYLAND_SUPPORTED)
    target_include_directories(Graphics PUBLIC ${SR_WAYLAND_GEN_DIR})
    target_link_libraries(Graphics PUBLIC wayland-client wayland-cursor xkbcommon)
endif()

if (SR_RENDER_GLFW)
    target_link_libraries(Graphics PUBLIC glfw)
    #target_include_directories(Graphics PUBLIC libs/glfw/include)
endif()

if (SR_RENDER_USE_VULKAN)
    target_link_libraries(Graphics PRIVATE EvoVulkan)
endif()

target_include_directories(Graphics PUBLIC inc)
target_include_directories(Graphics PUBLIC libs/inc)
target_include_directories(Graphics PUBLIC libs)

if (SR_RENDER_USE_VULKAN)
    target_include_directories(Graphics PUBLIC ${Vulkan_INCLUDE_DIRS})
    target_include_directories(Graphics PUBLIC libs/EvoVulkan/inc)
    if (DEFINED SR_VULKAN_LAYER_DIR AND EXISTS "${SR_VULKAN_LAYER_DIR}")
        target_compile_definitions(Graphics PRIVATE SR_VULKAN_LAYER_PATH="${SR_VULKAN_LAYER_DIR}")
    endif()
endif()

if (SR_USE_PCH)
    target_compile_definitions(Graphics PUBLIC SR_USE_PCH)
    target_precompile_headers(Graphics PUBLIC ${SR_COMMON_PCH_HEADER_PATH})
endif()

get_property(SR_UTILS_INCLUDE_DIRECTORIES_CONTENT GLOBAL PROPERTY SR_UTILS_INCLUDE_DIRECTORIES)
target_include_directories(Graphics PUBLIC ${SR_UTILS_INCLUDE_DIRECTORIES_CONTENT})

if (SR_RENDER_USE_EELY)
    include(cmake/eely.cmake)
endif()

get_property(SR_IMMEDIATE_GUI_INCLUDE_DIRECTORIES_CONTENT GLOBAL PROPERTY SR_IMMEDIATE_GUI_INCLUDE_DIRECTORIES)
target_include_directories(Graphics PUBLIC ${SR_IMMEDIATE_GUI_INCLUDE_DIRECTORIES_CONTENT})
target_link_libraries(Graphics PUBLIC ImmediateGUI)

set_target_properties(Graphics PROPERTIES
    BUILD_RPATH "\$ORIGIN"
    INSTALL_RPATH "\$ORIGIN"
)
