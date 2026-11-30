//
// Created by Monika on 26.05.2024.
//

#ifndef SR_ENGINE_GRAPHICS_UNIQUE_MATERIAL_H
#define SR_ENGINE_GRAPHICS_UNIQUE_MATERIAL_H

#include <Graphics/Material/BaseMaterial.h>

namespace SR_GRAPH_NS {
    /// Старый формат встроенного материала в сценах. Только загружается:
    /// владельцы материалов сразу заменяют его на Material (Material::FromLegacy).
    /// @hidden
    class SR_GRAPHICS_DLL_API UniqueMaterial : public BaseMaterial {
        SR_CLASS()
        using Super = BaseMaterial;
    public:
        using Ptr = SR_HTYPES_NS::SharedPtr<UniqueMaterial>;

    public:
        UniqueMaterial();
        ~UniqueMaterial() override;

    public:
        void SetMaterialData(const MaterialData::Ptr& pData) noexcept;
        SR_NODISCARD const MaterialData::Ptr& GetMaterialData() const noexcept override;
        SR_NODISCARD MaterialType GetMaterialType() const noexcept override;

    private:
        /// @property @noHeader @getter(GetMaterialData) @setter(SetMaterialData)
        mutable SR_GRAPH_NS::MaterialData::Ptr m_data;

    };
}

#endif //SR_ENGINE_GRAPHICS_UNIQUE_MATERIAL_H
