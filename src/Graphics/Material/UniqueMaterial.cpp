//
// Created by Monika on 26.05.2024.
//

#include <Graphics/Material/UniqueMaterial.h>

#include <Codegen/UniqueMaterial.generated.hpp>

namespace SR_GRAPH_NS {
    UniqueMaterial::UniqueMaterial() = default;

    UniqueMaterial::~UniqueMaterial() {
        SR_TRACY_ZONE;
        m_data.Reset();
    }

    void UniqueMaterial::SetMaterialData(const MaterialData::Ptr& pData) noexcept {
        m_data = pData;
    }

    const MaterialData::Ptr& UniqueMaterial::GetMaterialData() const noexcept {
        return m_data;
    }

    MaterialType UniqueMaterial::GetMaterialType() const noexcept {
        return MaterialType::Unique;
    }
}
