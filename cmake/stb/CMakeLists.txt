# Created by Monika on 15.12.2026.

add_library(SRStb STATIC Stb.cpp)

set_target_properties(SRStb PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    DISABLE_PRECOMPILE_HEADERS ON
    UNITY_BUILD OFF
)

target_include_directories(SRStb PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../libs/inc")
