//
// Created by Monika on 19.05.2024.
//

#include <Graphics/Material/FileMaterial.h>
#include <Graphics/Types/Shader.h>

#include <Utils/FileSystem/PathDataAccessor.h>

#include <Codegen/FileMaterial.generated.hpp>

namespace SR_GRAPH_NS {
    FileMaterialResource::FileMaterialResource() = default;

    bool FileMaterialResource::CreateTemplateMaterial(const SR_UTILS_NS::Path& rawPath) {
        SR_TRACY_ZONE;

        SR_UTILS_NS::Path&& path = rawPath.RemoveSubPath(SR_UTILS_NS::ResourceManager::Instance().GetResPath());

        auto&& pResource = SR_UTILS_NS::Asset::CreateNew<FileMaterialResource>(path);
        if (!pResource) {
            SR_ERROR("FileMaterialResource::CreateTemplateMaterial() : failed to create material resource! \n\tPath: " + path.ToString());
            return false;
        }

        MaterialData::Ptr pData = SRNew<MaterialData>();
        {
            pData->GetDefaultShaderData().SetShader("Engine/Shaders/SSAO/ssao_geometry.srsl");
            pData->SetSampler("diffuse", "Engine/Textures/default_improved.png");
            pData->SetData("color", SR_MATH_NS::FVector4(1.f, 1.f, 1.f, 1.f), ShaderVarType::Vec4);
        }
        pResource->SetData(pData.StaticCast<SR_UTILS_NS::AssetData>());

        if (!pResource->SaveAsset(path)) {
            SR_ERROR("FileMaterialResource::CreateTemplateMaterial() : failed to save material to file! \n\tPath: " + path.ToString());
            return false;
        }

        return true;
    }
}
