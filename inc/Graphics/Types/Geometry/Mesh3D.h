//
// Created by Nikita on 01.06.2021.
//

#ifndef SR_ENGINE_GRAPHICS_MESH_3D_H
#define SR_ENGINE_GRAPHICS_MESH_3D_H

#include <Utils/Types/IRawMeshHolder.h>
#include <Utils/Types/RefPool.h>

#include <Graphics/Types/Geometry/IndexedMesh.h>

namespace SR_GTYPES_NS {
    /// @category(Render)
    class SR_GRAPHICS_DLL_API Mesh3D final : public IndexedMesh, public SR_HTYPES_NS::IRawMeshHolder {
        using Super = IndexedMesh;
        SR_CLASS()
    public:
        SR_NODISCARD static SR_HTYPES_NS::RefPool<Mesh3D, 256>& GetRefPool();

        void UseMaterial(SR_GTYPES_NS::Shader& shader) override;
        void UseModelMatrix(SR_GTYPES_NS::Shader& shader) override;

        void OnRawMeshChanged() override;
        bool OnResourceReloaded(SR_UTILS_NS::StringAtom resourceId) override;

        SR_NODISCARD bool IsCalculatable() const override;
        SR_NODISCARD const SR_HTYPES_NS::FastMemoryArray<uint32_t>& GetIndices() const override;
        SR_NODISCARD const SR_UTILS_NS::VertexDataBuffer& GetVertices() const override;

    private:
        /// @virtualProperty(geometryName) @getter(GetGeometryName) @dontSave @readOnly
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(meshPath) @getter(GetMeshPath) @setter(SetRawMesh)
        /// @customArgs(pick: enabled, filter name: Meshes, relative: resources)
        /// @customArg(filter value: fbx,blend,obj,pmx,stl,dae)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(meshId) @getter(GetMeshId) @setter(SetMeshId)
        SR_VIRTUAL_PROPERTY

    };
}

#endif //SR_ENGINE_GRAPHICS_MESH_3D_H
