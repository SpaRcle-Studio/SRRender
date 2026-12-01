//
// Created by Monika on 30.11.2026.
//

#include <Graphics/Material/Material.h>
#include <Graphics/Material/FileMaterial.h>
#include <Graphics/Material/UniqueMaterial.h>

#include <Codegen/Material.generated.hpp>

namespace SR_GRAPH_NS {
    SR_HTYPES_NS::RefPool<Material, 256>& Material::GetRefPool() {
        static SR_HTYPES_NS::RefPool<Material, 256>* pPool = new SR_HTYPES_NS::RefPool<Material, 256>();
        return *pPool;
    }

    Material::Material()
        : Super()
        , m_source(FileMaterialResource::GetClassStaticName(), MaterialData::GetClassStaticName())
    { }

    Material::~Material() {
        SR_TRACY_ZONE;
        DeInitMaterialDataSubscriptions();
        m_data.Reset();
    }

    BaseMaterial::Ptr Material::Load(const SR_UTILS_NS::Path& path) {
        SR_TRACY_ZONE;

        Material::Ptr pMaterial = SRNew<Material>();
        if (!pMaterial->m_source.SetFile(path)) {
            SR_ERROR("Material::Load() : failed to load material!\n\tPath: {}", path);
            return nullptr;
        }

        return pMaterial.StaticCast<BaseMaterial>();
    }

    BaseMaterial::Ptr Material::LoadAsEmbedded(const SR_UTILS_NS::Path& path) {
        SR_TRACY_ZONE;

        Material::Ptr pMaterial = SRNew<Material>();
        if (!pMaterial->m_source.SetFile(path) || !pMaterial->m_source.MakeEmbedded()) {
            SR_ERROR("Material::LoadAsEmbedded() : failed to load material!\n\tPath: {}", path);
            return nullptr;
        }

        return pMaterial.StaticCast<BaseMaterial>();
    }

    BaseMaterial::Ptr Material::CreateEmbedded() {
        Material::Ptr pMaterial = SRNew<Material>();
        if (!pMaterial->m_source.MakeEmbedded()) {
            SR_ERROR("Material::CreateEmbedded() : failed to create material data!");
            return nullptr;
        }
        return pMaterial.StaticCast<BaseMaterial>();
    }

    BaseMaterial::Ptr Material::FromLegacy(const BaseMaterial::Ptr& pMaterial) {
        if (!pMaterial) {
            return pMaterial;
        }

        if (auto&& pFileMaterial = dynamic_cast<const FileMaterial*>(pMaterial.Get())) {
            Material::Ptr pNewMaterial = SRNew<Material>();
            if (!pFileMaterial->GetMaterialPath().IsEmpty() && !pNewMaterial->m_source.SetFile(pFileMaterial->GetMaterialPath())) {
                SR_ERROR("Material::FromLegacy() : failed to load material!\n\tPath: {}", pFileMaterial->GetMaterialPath());
            }
            return pNewMaterial.StaticCast<BaseMaterial>();
        }

        if (auto&& pUniqueMaterial = dynamic_cast<const UniqueMaterial*>(pMaterial.Get())) {
            Material::Ptr pNewMaterial = SRNew<Material>();
            if (auto&& pData = pUniqueMaterial->GetMaterialData()) {
                pNewMaterial->m_source.SetEmbedded(pData.StaticCast<SR_UTILS_NS::AssetData>());
            }
            else {
                pNewMaterial->m_source.MakeEmbedded();
            }
            return pNewMaterial.StaticCast<BaseMaterial>();
        }

        return pMaterial;
    }

    BaseMaterial::Ptr Material::Instantiate(const BaseMaterial::Ptr& pMaterial) {
        auto&& pSource = dynamic_cast<const Material*>(pMaterial.Get());
        if (!pSource) {
            return pMaterial;
        }

        Material::Ptr pNewMaterial = SRNew<Material>();
        pNewMaterial->m_source = pSource->m_source;
        return pNewMaterial.StaticCast<BaseMaterial>();
    }

    BaseMaterial::Ptr Material::MakeEmbeddedCopy() const {
        Material::Ptr pMaterial = SRNew<Material>();
        pMaterial->m_source = m_source;

        if (!pMaterial->m_source.MakeEmbedded()) {
            SR_ERROR("Material::MakeEmbeddedCopy() : failed to copy material data!\n\tPath: {}", m_source.GetPath());
            return nullptr;
        }

        return pMaterial.StaticCast<BaseMaterial>();
    }

    const MaterialData::Ptr& Material::GetMaterialData() const noexcept {
        const_cast<Material*>(this)->SyncSource();
        return m_data;
    }

    MaterialType Material::GetMaterialType() const noexcept {
        switch (m_source.GetMode()) {
            case SR_UTILS_NS::AssetSlotMode::File:
                return MaterialType::File;
            case SR_UTILS_NS::AssetSlotMode::Embedded:
                return MaterialType::Unique;
            default:
                return MaterialType::None;
        }
    }

    void Material::SyncSource() {
        /// Источник меняется в инспекторе прямо в поле, а файл может перезагрузиться,
        /// поэтому изменения замечаются здесь, при обращении к данным.
        auto&& pData = m_source.GetDataBase();
        const uint64_t revision = m_source.GetRevision();

        if (revision == m_syncedRevision && pData == m_pSyncedData) SR_LIKELY_ATTRIBUTE {
            return;
        }

        SR_TRACY_ZONE;

        const bool isFirstSync = m_syncedRevision == SR_UINT64_MAX;

        m_syncedRevision = revision;
        m_pSyncedData = pData;

        DeInitMaterialDataSubscriptions();

        auto&& pMaterialData = dynamic_cast<MaterialData*>(pData);
        if (pData && !pMaterialData) {
            SR_ERROR("Material::SyncSource() : data has wrong type \"{}\"!\n\tPath: {}", pData->GetMeta()->GetFactoryName(), m_source.GetPath());
        }

        m_data = pMaterialData ? MaterialData::Ptr(pMaterialData) : MaterialData::Ptr();

        if (m_data) {
            InitMaterialDataSubscriptions();
        }

        /// Первая синхронизация бывает уже при регистрации объекта в рендере: перерегистрация там зациклилась бы
        if (isFirstSync) {
            return;
        }

        OnShaderChanged();

        if (!m_registerObjects.IsEmpty()) {
            OnPropertyChanged(false);
        }
    }
}
