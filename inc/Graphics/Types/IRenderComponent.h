//
// Created by Monika on 22.05.2023.
//

#ifndef SR_ENGINE_I_RENDER_COMPONENT_H
#define SR_ENGINE_I_RENDER_COMPONENT_H

#include <Graphics/Utils/MeshUtils.h>
#include <Graphics/Render/RenderQueue.h>

#include <Utils/ECS/Component.h>
#include <Utils/Math/AABB.h>
#include <Utils/UI/MaskInfo.h>
#include <Utils/Types/Optional.h>

namespace SR_GRAPH_NS {
    class RenderScene;
}

namespace SR_GTYPES_NS {
    class Camera;

    struct RenderComponentMotionHistory {
        SR_MATH_NS::Matrix4x4 matrix;
        SR_MATH_NS::Matrix4x4 previousMatrix;
        /// Кадр RenderScene, в который matrix последний раз изменилась
        uint64_t frame = 0;
        bool hasMotion = false;
        bool isQueued = false;
    };

    struct IRenderComponentInternalData {
        IRenderComponentInternalData() = default;
        IRenderComponentInternalData(const IRenderComponentInternalData& other);
        IRenderComponentInternalData& operator=(const IRenderComponentInternalData& other);
        ~IRenderComponentInternalData();

        SR_MATH_NS::AABB aabb;
        SR_UTILS_NS::VertexLayoutDescription vertexLayoutDescription;
        uint32_t materialRegisterId = SR_ID_INVALID;
        SR_UTILS_NS::Vector<RenderQueueLink> renderQueues;
        /// Создаётся при первом обновлении uniform'ов с включёнными векторами движения; копия начинает без истории
        RenderComponentMotionHistory* pMotionHistory = nullptr;
    };

    /// @hidden @abstract @category(Render)
    class SR_GRAPHICS_DLL_API IRenderComponent : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;
    public:
        using CameraPtr = SR_HTYPES_NS::Ref<Camera>;

    public:
        ~IRenderComponent() override;

        void OnEnable() override;
        void OnDisable() override;
        void OnDestroy() override;
        void OnLayerChanged() override;
        void OnPriorityChanged() override;
        void OnMatrixDirty() override;

        SR_NODISCARD CameraPtr GetCamera() const;
        SR_NODISCARD RenderScene* TryGetRenderScene() const;
        SR_NODISCARD RenderScene* GetRenderScene() const;
        SR_NODISCARD Pipeline* GetPipeline() const noexcept;
        SR_NODISCARD Pipeline* TryGetPipeline() const noexcept;

        SR_NODISCARD virtual SR_UTILS_NS::Optional<int32_t> GetIBO() const;
        SR_NODISCARD virtual SR_UTILS_NS::Optional<int32_t> GetVBO() const;

        /// registration API
        void ReRegisterRenderObject();
        void UnRegisterRenderObject();
        void OnReRegistered();
        void SetRegistrationInfo(const SR_UTILS_NS::Optional<RenderObjectRegistrationInfoInternal>& info);
        SR_NODISCARD RenderObjectRegistrationInfo CreateRegistrationInfo() const;
        SR_NODISCARD bool IsWaitReRegister() const noexcept { return m_isWaitReRegister; }
        SR_NODISCARD bool IsRenderObjectRegistered() const noexcept;
        SR_NODISCARD const RenderObjectRegistrationInfoInternal& GetRegistrationInfo() const noexcept;
        SR_NODISCARD SR_UTILS_NS::Vector<RenderQueueLink>& GetRenderQueues() noexcept;

        /// render API
        void MarkUniformsDirty();
        void MarkMaterialDirty();
        void SetMaterial(const SR_HTYPES_NS::Ref<SR_GRAPH_NS::BaseMaterial>& pMaterial);
        /// @method
        void SetMaterial(const SR_UTILS_NS::Path& path);
        virtual void FreeVideoMemory() { }
        virtual void SetVertexLayoutDescription(const SR_UTILS_NS::VertexLayoutDescription& description);
        virtual void UseMaterial(SR_GTYPES_NS::Shader& shader);
        virtual void UseSamplers(SR_GTYPES_NS::Shader& shader);
        virtual void UseModelMatrix(SR_GTYPES_NS::Shader& shader) { }
        /// PREVIOUS_MODEL_MATRIX - матрица трансформа на прошлом кадре RenderScene
        void UseMotionUniforms(SR_GTYPES_NS::Shader& shader);
        /// Снимок матрицы кадра для объекта, у которого она менялась (RenderScene::Update, и для скрытых объектов)
        void UpdateMotionHistory(uint64_t frame);
        /// Матрица прошлого кадра отличается от текущей: UBO кадров с этим значением нужно перезаписать, когда объект остановится
        SR_NODISCARD bool HasMotion() const noexcept;
        SR_NODISCARD const SR_UTILS_NS::VertexLayoutDescription& GetVertexLayoutDescription() const noexcept;
        SR_NODISCARD virtual SR_UTILS_NS::VertexLayoutDescriptionsRef GetShaderVertexLayoutDescriptions() const noexcept;
        SR_NODISCARD virtual const SR_UTILS_NS::UI::MaskInfo& GetMaskInfo() const;
        SR_NODISCARD const SR_MATH_NS::AABB& GetAABB() const;
        SR_NODISCARD virtual const SR_MATH_NS::AABB* GetCustomBounds() const { return nullptr; }
        SR_NODISCARD const SR_HTYPES_NS::Ref<SR_GRAPH_NS::BaseMaterial>& GetMaterial() const noexcept { return m_material; }
        SR_NODISCARD SR_HTYPES_NS::Ref<SR_GRAPH_NS::BaseMaterial>& GetMaterial() noexcept { return m_material; }
        SR_NODISCARD virtual FrustumCullingType GetFrustumCullingType() const noexcept { return FrustumCullingType::None; }
        /// Порядок внутри слоя, меньший рисуется раньше; при равном порядок шейдеров произвольный и меняется между запусками.
        /// Постоянен, пока объект зарегистрирован. У объектов с TransformRect действует его приоритет
        SR_NODISCARD virtual int64_t GetRenderPriority() const noexcept { return 0; }
        SR_NODISCARD virtual int32_t GetVirtualUBO() const { return SR_ID_INVALID; }
        SR_NODISCARD virtual bool IsSupportShadows() const { return false; }
        SR_NODISCARD bool IsCastShadows() const noexcept { return m_castShadows && IsSupportShadows(); }
        SR_NODISCARD bool IsUseColorBuffer() const noexcept { return m_useColorBuffer; }

        void SetCastShadows(bool castShadows);
        void SetUseColorBuffer(bool useColorBuffer);
        void SetAABB(const SR_MATH_NS::AABB& aabb);
        void SetAABBDirty();

        virtual void Draw() { }
        virtual bool Bind() { return true; }
        virtual void UseSSBO() { }

    protected:
        /// false - активный объект не попадает в очереди рендера. При смене значения регистрацию меняет сам объект
        SR_NODISCARD virtual bool IsRegistrationAllowed() const noexcept { return true; }

    private:
        IRenderComponentInternalData& GetInternalData() const;
        void MarkCullingDirty();

    protected:
        bool m_hasErrors     = false;
        bool m_dirtyMaterial = false;

    private:
        bool m_isWaitReRegister    : 2 = false;
        bool m_isDestroyingState   : 2 = false;
        mutable bool m_isAABBDirty : 2 = true;

        /// @property @setter(SetMaterial) @getter(GetMaterial) @inspector(MaterialPropertyDrawer)
        SR_HTYPES_NS::Ref<BaseMaterial> m_material;
        /// @property @propertyCondition(IsSupportShadows) @onChanged(ReRegisterRenderObject) @tooltip(Включает/выключает отбрасывание теней объектом)
        /// @group(Rendering)
        bool m_castShadows = true;
        /// @property @onChanged(ReRegisterRenderObject) @group(Rendering)
        bool m_useColorBuffer = true;

        SR_MATH_NS::AABB m_aabb = SR_MATH_NS::AABB::UnitCube();

        mutable SR_UTILS_NS::RawPointerHolder<IRenderComponentInternalData> m_internalData;
        mutable RenderScene* m_renderScene = nullptr;
        SR_UTILS_NS::Optional<RenderObjectRegistrationInfoInternal> m_registrationInfo;

    };

    /// @hidden @abstract @category(Render)
    class SR_GRAPHICS_DLL_API UIRenderComponent : public IRenderComponent {
        SR_CLASS()
        using Super = IRenderComponent;
    public:
        ~UIRenderComponent() override;

    public:
        SR_NODISCARD bool IsActive() const noexcept override;
        SR_NODISCARD int32_t GetVirtualUBO() const override { return m_virtualUBO; }
        SR_NODISCARD const SR_UTILS_NS::UI::MaskInfo& GetMaskInfo() const override;
        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }

        void OnMaskDirty() override;
        void FreeVideoMemory() override;
        void UseModelMatrix(Shader& shader) override;
        /// @method
        void SetSubtreeOpacity(float_t opacity);

    protected:
        bool m_isCalculated = false;
        int32_t m_virtualUBO = SR_ID_INVALID;
        int32_t m_virtualDescriptor = SR_ID_INVALID;

    private:
        static void ApplySubtreeOpacity(SR_UTILS_NS::SceneObject& object, float_t opacity);
        float_t m_opacity = 1.f;
        mutable bool m_isMaskDirty = true;
        mutable SR_UTILS_NS::UI::MaskInfo m_maskInfo;

    };
}

#endif //SR_ENGINE_I_RENDER_COMPONENT_H
