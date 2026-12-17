//
// Created by Monika on 08.02.2025.
//

#ifndef SR_ENGINE_GRAPHICS_MATERIAL_DATA_H
#define SR_ENGINE_GRAPHICS_MATERIAL_DATA_H

#include <Graphics/Types/Shader.h>
#include <Graphics/Types/Texture.h>

#include <Utils/Serialization/Serializable.h>
#include <Utils/Resources/DataAsset.h>

namespace SR_GRAPH_NS {
    class MaterialData;

    enum class MaterialPropertyChangeResult : uint8_t {
        None, Error, Update, ReDraw
    };

    struct SR_GRAPHICS_DLL_API MaterialShaderProperty : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    private:
        using Super = SR_UTILS_NS::Serializable;

    public:
        void Save(SR_UTILS_NS::ISerializer& serializer) const override;
        bool Load(SR_UTILS_NS::IDeserializer& deserializer) override;

    public:
        uint32_t editorOrder = 0;
        SR_UTILS_NS::StringAtom displayName;
        SR_UTILS_NS::Optional<ShaderPropertyData> data;

        /// @property
        SR_UTILS_NS::StringAtom id;
        /// @property
        ShaderVarType type = ShaderVarType::Unknown;
        /// @property
        bool pushConstant = false;

        bool operator==(const MaterialShaderProperty& other) const;
        bool operator!=(const MaterialShaderProperty& other) const { return !(*this == other); }

    };

    struct SR_GRAPHICS_DLL_API MaterialShaderData : public SR_UTILS_NS::Serializable {
        using Super = SR_UTILS_NS::Serializable;

        SR_STRUCT()

        ~MaterialShaderData() override;

        /// @property
        SR_UTILS_NS::Path shaderPath;

        /// @property
        SR_UTILS_NS::Vector<MaterialShaderProperty> uniforms;
        /// @property
        SR_UTILS_NS::Vector<MaterialShaderProperty> samplers;
        /// @property
        MaterialStageUseType useType = MaterialStageUseType::Full;

        void Save(SR_UTILS_NS::ISerializer& serializer) const override;

        void OnPreLoad() override;
        void OnPostLoad() override;

        void CloneTo(SR_UTILS_NS::SRClass& clone) const override;

        void SetShader(const SR_UTILS_NS::Path& path);
        void SetShader(SR_GTYPES_NS::Shader::Ptr pShader);

        void ForEachProperty(const SR_HTYPES_NS::Function<void(MaterialShaderProperty&)>& func);
        void ForEachProperty(const SR_HTYPES_NS::Function<void(const MaterialShaderProperty&)>& func) const;

        MaterialPropertyChangeResult SR_FASTCALL SetData(SR_UTILS_NS::StringAtom id, const ShaderPropertyData& v, ShaderVarType type) noexcept;

        SR_NODISCARD SR_GTYPES_NS::Texture::Ptr GetSamplerTexture(SR_UTILS_NS::StringAtom id) const noexcept;

        void UpdateProperties();
        void Init();

        void SR_FASTCALL OnSamplerChanged(SR_GTYPES_NS::Texture::Ptr pOldTexture, SR_GTYPES_NS::Texture::Ptr pNewTexture) noexcept;

        SR_NODISCARD SR_GTYPES_NS::Shader* GetShader() const noexcept { return pShader ? pShader.GetResource().Get() : nullptr; }

        MaterialData* pOwnedMaterialData = nullptr;
        SR_UTILS_NS::ResourceRef<SR_GTYPES_NS::Shader> pShader;

        SR_UTILS_NS::Subscription* m_shaderSubscription = nullptr;
        struct TextureSubscription {
            SR_UTILS_NS::Subscription* pSubscription = nullptr;
            uint32_t samplersCount = 0;
        };
        SR_UTILS_NS::Map<SR_GTYPES_NS::Texture::Ptr, TextureSubscription> m_textureSubscriptions;

        bool operator==(const MaterialShaderData& other) const;
        bool operator!=(const MaterialShaderData& other) const { return !(*this == other); }

    };

    /// @inspector(MaterialDataPropertyDrawer) @noCopyable @noMovable
    class SR_GRAPHICS_DLL_API MaterialData final : public SR_UTILS_NS::AssetData
        , public SR_UTILS_NS::NonCopyable
        , public SR_UTILS_NS::SubscriptionHolder
    {
        using Super = SR_UTILS_NS::AssetData;
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<MaterialData>;

        SR_INLINE_STATIC const SR_UTILS_NS::StringAtom PROPERTY_CHANGED_EVENT = "PropertyChanged";
        SR_INLINE_STATIC const SR_UTILS_NS::StringAtom SHADER_CHANGED_EVENT = "ShaderChanged";
        SR_INLINE_STATIC const SR_UTILS_NS::StringAtom ONLY_UNIFORMS_BOOL_ID = "OnlyUniforms";

        MaterialData();
        ~MaterialData() override;

        void UseUniforms(SR_GTYPES_NS::Shader& shader);
        void UseSamplers(SR_GTYPES_NS::Shader& shader);

        SR_NODISCARD MaterialShaderData& GetDefaultShaderData() noexcept { return m_defaultShader; }
        SR_NODISCARD const MaterialShaderData& GetDefaultShaderData() const noexcept { return m_defaultShader; }
        SR_NODISCARD const SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, SR_UTILS_NS::String>& GetShaderDefines() const noexcept { return m_shaderDefines; }

        void SR_FASTCALL SetSampler(SR_UTILS_NS::StringAtom id, const SR_UTILS_NS::Path& path) noexcept;
        void SR_FASTCALL SetData(SR_UTILS_NS::StringAtom id, const ShaderPropertyData& v, ShaderVarType type) noexcept;

        void OnPropertyChanged(bool onlyUniforms);
        void AddShaderDefine(SR_UTILS_NS::StringAtom define, SR_UTILS_NS::StringView value = SR_UTILS_NS::StringView());
        void RemoveShaderDefine(SR_UTILS_NS::StringAtom define);
        void SwitchShaderDefine(SR_UTILS_NS::StringAtom define, bool enabled);

        void OnShaderChanged();

    private:
        void OnShaderDefinesChanged();

        SR_NODISCARD bool IsNormalMappingEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_NORMAL) == 1; }
        SR_NODISCARD bool IsRoughnessEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_ROUGHNESS) == 1; }
        SR_NODISCARD bool IsDetailWeightEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_DETAIL_WEIGHT) == 1; }
        SR_NODISCARD bool IsSSSEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_SSS) == 1; }
        SR_NODISCARD bool IsMetalicEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_METALIC) == 1; }
        SR_NODISCARD bool IsAlphaMaskEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_ALPHA_MASK) == 1; }
        SR_NODISCARD bool IsSkeletalAnimationEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_SKELETON) == 1; }
        SR_NODISCARD bool IsAlphaEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_ALPHA) == 1; }
        SR_NODISCARD bool IsBlendingDisabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_DISABLE_BLENDING) == 1; }
        SR_NODISCARD bool IsEmissionEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_EMISSION) == 1; }
        SR_NODISCARD bool IsORMEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_ORM) == 1; }
        SR_NODISCARD bool IsHeightEnabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_HAS_HEIGHT) == 1; }
        SR_NODISCARD bool IsCullingDisabled() const { return m_shaderDefines.count(SHADER_MACRO_SR_DEFINE_DISABLE_CULLING) == 1; }

        void SetNormalMappingEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_NORMAL, enabled); }
        void SetRoughnessEnabled(bool disabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_ROUGHNESS, disabled); }
        void SetDetailWeightEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_DETAIL_WEIGHT, enabled); }
        void SetSSSEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_SSS, enabled); }
        void SetMetalicEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_METALIC, enabled); }
        void SetAlphaMaskEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_ALPHA_MASK, enabled); }
        void SetSkeletalAnimationEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_SKELETON, enabled); }
        void SetAlphaEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_ALPHA, enabled); }
        void SetBlendingDisabled(bool disabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_DISABLE_BLENDING, disabled); }
        void SetEmissionEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_EMISSION, enabled); }
        void SetORMEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_ORM, enabled); }
        void SetHeightEnabled(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_HAS_HEIGHT, enabled); }
        void SetDisableCulling(bool enabled) { SwitchShaderDefine(SHADER_MACRO_SR_DEFINE_DISABLE_CULLING, enabled); }

    private:
        /// @property @onChanged(OnShaderDefinesChanged)
        SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, SR_UTILS_NS::String> m_shaderDefines;

        /// @property @hidden
        MaterialShaderData m_defaultShader;

        /// @virtualProperty(hasSkeleton) @getter(IsSkeletalAnimationEnabled) @setter(SetSkeletalAnimationEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasAlphaMask) @getter(IsAlphaMaskEnabled) @setter(SetAlphaMaskEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(disableCulling) @getter(IsCullingDisabled) @setter(SetDisableCulling) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasNormals) @getter(IsNormalMappingEnabled) @setter(SetNormalMappingEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasMetalic) @getter(IsMetalicEnabled) @setter(SetMetalicEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasDetailWeight) @getter(IsDetailWeightEnabled) @setter(SetDetailWeightEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasRoughness) @getter(IsRoughnessEnabled) @setter(SetRoughnessEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasEmission) @getter(IsEmissionEnabled) @setter(SetEmissionEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasSSS) @getter(IsSSSEnabled) @setter(SetSSSEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasAlpha) @getter(IsAlphaEnabled) @setter(SetAlphaEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(disableBlending) @getter(IsBlendingDisabled) @setter(SetBlendingDisabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasORM) @getter(IsORMEnabled) @setter(SetORMEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(hasHeight) @getter(IsHeightEnabled) @setter(SetHeightEnabled) @dontSave @group(Params)
        SR_VIRTUAL_PROPERTY


    };
}

#endif //SR_ENGINE_GRAPHICS_MATERIAL_DATA_H
