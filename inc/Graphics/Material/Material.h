//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_MATERIAL_H
#define SR_ENGINE_GRAPHICS_MATERIAL_H

#include <Graphics/Material/BaseMaterial.h>

#include <Utils/Resources/AssetSlot.h>
#include <Utils/Types/RefPool.h>

namespace SR_GRAPH_NS {
    /// Материал, данные которого берутся из файла .mat или хранятся внутри владельца.
    /// Объект материала у каждого владельца свой, общими бывают только данные файла.
    class SR_GRAPHICS_DLL_API Material final : public BaseMaterial {
        SR_CLASS()
        using Super = BaseMaterial;
    public:
        using Ptr = SR_HTYPES_NS::Ref<Material>;

    public:
        Material();
        ~Material() override;

    public:
        SR_NODISCARD static SR_HTYPES_NS::RefPool<Material, 256>& GetRefPool();

        SR_NODISCARD static BaseMaterial::Ptr Load(const SR_UTILS_NS::Path& path);
        SR_NODISCARD static BaseMaterial::Ptr LoadAsEmbedded(const SR_UTILS_NS::Path& path);
        SR_NODISCARD static BaseMaterial::Ptr CreateEmbedded();

        /// Заменяет материалы старого формата (FileMaterial, UniqueMaterial), остальные возвращает как есть.
        SR_NODISCARD static BaseMaterial::Ptr FromLegacy(const BaseMaterial::Ptr& pMaterial);

        /// Новый объект с тем же источником: данные файла остаются общими, встроенные копируются.
        /// Режим источника меняется у объекта на месте, поэтому раздаваемые многим владельцам материалы копируются.
        SR_NODISCARD static BaseMaterial::Ptr Instantiate(const BaseMaterial::Ptr& pMaterial);

        /// Новый материал со встроенной копией данных этого.
        SR_NODISCARD BaseMaterial::Ptr MakeEmbeddedCopy() const;

    public:
        SR_NODISCARD const MaterialData::Ptr& GetMaterialData() const noexcept override;
        SR_NODISCARD MaterialType GetMaterialType() const noexcept override;

        SR_NODISCARD const SR_UTILS_NS::AssetSlot& GetSource() const noexcept { return m_source; }
        SR_NODISCARD SR_UTILS_NS::AssetSlot& GetSource() noexcept { return m_source; }

    private:
        void SyncSource();

    private:
        /// @property @noHeader
        SR_UTILS_NS::AssetSlot m_source;

        mutable MaterialData::Ptr m_data;
        SR_UTILS_NS::AssetData* m_pSyncedData = nullptr;
        uint64_t m_syncedRevision = SR_UINT64_MAX;

    };
}

#endif //SR_ENGINE_GRAPHICS_MATERIAL_H
