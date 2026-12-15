//
// Created by Monika on 15.12.2026.
//

#if defined(_MSC_VER) && defined(_DEBUG)
    #include <malloc.h>

    /// malloc отладочной CRT заполняет весь блок под общей блокировкой кучи: большой буфер останавливает все потоки
    #define STBI_MALLOC(size) _malloc_base(size)
    #define STBI_REALLOC(pMemory, size) _realloc_base(pMemory, size)
    #define STBI_FREE(pMemory) _free_base(pMemory)
#endif

#include <stbi/stb_image.c> /// NOLINT
#include <stbi/stb_image_write.c> /// NOLINT
