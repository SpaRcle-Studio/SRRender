//
// Created by Monika on 19.05.2024.
//

#ifndef SR_ENGINE_GRAPHICS_FILE_MATERIAL_H
#define SR_ENGINE_GRAPHICS_FILE_MATERIAL_H

#include <Graphics/Material/BaseMaterial.h>

#include <Utils/Resources/DataAsset.h>

namespace SR_GRAPH_NS {
    /// @extension(mat)
    class FileMaterialResource final : public SR_UTILS_NS::DataAsset {
        SR_CLASS()
        using Super = SR_UTILS_NS::DataAsset;
    public:
        using Ptr = SR_HTYPES_NS::SharedPtr<FileMaterialResource>;

    public:
        FileMaterialResource();

    public:
        SR_NODISCARD static bool CreateTemplateMaterial(const SR_UTILS_NS::Path& path);

    };

    /// Старый формат ссылки на файл материала в сценах. Только загружается:
    /// владельцы материалов сразу заменяют его на Material (Material::FromLegacy).
    /// @hidden
    class SR_GRAPHICS_DLL_API FileMaterial final : public BaseMaterial {
        using Super = BaseMaterial;
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::SharedPtr<FileMaterial>;

    public:
        SR_NODISCARD MaterialType GetMaterialType() const noexcept override { return MaterialType::File; }

        SR_NODISCARD const SR_UTILS_NS::Path& GetMaterialPath() const noexcept { return m_materialPath; }
        void SetMaterialPath(const SR_UTILS_NS::Path& path) noexcept { m_materialPath = path; }

    private:
        /// @virtualProperty(materialPath) @getter(GetMaterialPath) @setter(SetMaterialPath)
        SR_VIRTUAL_PROPERTY

        SR_UTILS_NS::Path m_materialPath;

    };
}

#endif //SR_ENGINE_GRAPHICS_FILE_MATERIAL_H
