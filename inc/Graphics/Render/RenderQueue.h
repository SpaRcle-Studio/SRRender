//
// Created by Monika on 02.06.2024.
//

#ifndef SR_ENGINE_GRAPHICS_MESH_RENDER_QUEUE_H
#define SR_ENGINE_GRAPHICS_MESH_RENDER_QUEUE_H

#include <Graphics/Utils/MeshUtils.h>
#include <Graphics/Utils/Frustum.h>
#include <Graphics/Loaders/SRSL.h>

#include <Utils/Types/RefObject.h>
#include <Utils/Types/SortedVector.h>
#include <Utils/Types/FastMemoryArray.h>
#include <Utils/Types/Vector.h>
#include <Utils/Types/Pair.h>

namespace SR_GTYPES_NS {
    class Shader;
    class Mesh;
}

namespace SR_GRAPH_NS {
    namespace Memory {
        class UBOManager;
    }
    class MeshDrawerPass;
    class RenderStrategy;
    class RenderContext;
    class RenderScene;
    class Pipeline;
    class RenderQueue;

    /// Состояние объекта хранит очередь, у объекта — только ссылки на него
    struct RenderQueueLink {
        RenderQueue* pQueue = nullptr;
        uint32_t objectIndex = static_cast<uint32_t>(SR_ID_INVALID);
    };

    class SR_GRAPHICS_DLL_API RenderQueue : public SR_HTYPES_NS::RefObject<RenderQueue, SR_UTILS_NS::RefOwnership::External> {
        using Super = SR_HTYPES_NS::RefObject<RenderQueue, SR_UTILS_NS::RefOwnership::External>;
        using ShaderPtr = SR_HTYPES_NS::Ref<SR_GTYPES_NS::Shader>;
        using VBO = uint32_t;
        using Layer = SR_UTILS_NS::StringAtom;

    public:
        enum QueueState : uint8_t {
            QUEUE_STATE_OK = 0,

            QUEUE_STATE_ERROR          = 1 << 1,
            QUEUE_STATE_VBO_ERROR      = QUEUE_STATE_ERROR | 1 << 2,
            QUEUE_STATE_SHADER_ERROR   = QUEUE_STATE_ERROR | 1 << 3,
            QUEUE_STATE_NOT_RENDERED   = QUEUE_STATE_ERROR | 1 << 4,
            QUEUE_STATE_WAIT_REGISTER  = QUEUE_STATE_ERROR | 1 << 5,
            QUEUE_STATE_MISSING_SHADER = QUEUE_STATE_ERROR | 1 << 6,
            QUEUE_STATE_INVISIBLE      = QUEUE_STATE_ERROR | 1 << 7,
        };
        typedef uint8_t QueueStateFlags;

        /// Смена видимости перезаписывает командные буферы всех кадров, поэтому видимый объект скрывается
        /// только за раздвинутым фрустумом (доля кадра), а появляется по точной проверке
        static constexpr float_t FrustumCullingHideMargin = 0.1f;

        /// Объект без своего VBO (в отличие от SR_INVALID_VBO — не ошибка): очередь не группирует его по буферу
        static constexpr VBO NoVBO = SR_UINT32_MAX - 1;

        struct MeshInfo {
            SR_GTYPES_NS::IRenderComponent* pObject = nullptr;
            SR_GTYPES_NS::Shader* pShader = nullptr;
            int64_t priority = 0;
            VBO vbo = NoVBO;
            uint32_t objectIndex = static_cast<uint32_t>(SR_ID_INVALID);
            QueueStateFlags state = QUEUE_STATE_NOT_RENDERED;

            bool operator==(const MeshInfo& other) const noexcept;
        };

        struct ObjectState {
            SR_GTYPES_NS::IRenderComponent* pObject = nullptr;
            SR_GTYPES_NS::Shader* pShader = nullptr;
            uint32_t poolId = static_cast<uint32_t>(SR_ID_INVALID);
            uint16_t dirtyUniformsFrames = 0;
            bool inUpdateQueue = false;
            bool isVisible = true;
        };

        struct RenderQueueLessPredicate {
            SR_NODISCARD bool operator()(const MeshInfo& left, const MeshInfo& right) const noexcept;
        };

        using Queue = SR_UTILS_NS::SortedVector<MeshInfo, RenderQueueLessPredicate>;

    public:
        RenderQueue(RenderStrategy* pStrategy, MeshDrawerPass* pDrawer);
        virtual ~RenderQueue();

        void Register(const RenderObjectRegistrationInfo& info);
        void UnRegister(const RenderObjectRegistrationInfo& info, bool* pInUpdateQueue);

        void Init();

        bool Render();
        void Update();

        bool UpdateFrustumCulling(const Frustum& frustum);
        void SetFrustumCullingAllowed(bool allowed) { m_isFrustumAllowed = allowed; }

        void MarkObjectDirty(uint32_t objectIndex);

        SR_NODISCARD const SR_UTILS_NS::Vector<SR_UTILS_NS::Pair<Layer, Queue>>& GetQueues() const noexcept { return m_queues; }

    protected:
        virtual void CustomDrawMesh(const MeshInfo& info) { }

        SR_NODISCARD MeshDrawerPass* GetMeshDrawerPass() const noexcept { return m_meshDrawerPass; }

    private:
        void UpdateShaders();
        void UpdateMeshes();
        void UpdateAllMeshes();

        SR_NODISCARD bool IsSuitable(const RenderObjectRegistrationInfo& info) const;

        void Render(const SR_UTILS_NS::StringAtom& layer, Queue& queue);

        SR_NODISCARD MeshInfo* SR_FASTCALL FindNextShader(Queue& queue, MeshInfo* pElement);
        SR_NODISCARD MeshInfo* SR_FASTCALL FindNextVBO(Queue& queue, MeshInfo* pElement);

        bool SR_FASTCALL UseShader(SR_GTYPES_NS::Shader* pShader);

        void PrepareLayers();

        SR_NODISCARD uint32_t AllocateObject();
        void FreeObject(uint32_t objectIndex);
        void EnqueueUpdate(uint32_t objectIndex);

    protected:
        bool m_customMeshDraw = false;

    private:
        bool m_multiFrameMode = false;
        bool m_updateMeshesOnDemand = false;
        bool m_rendered = false;
        bool m_isInitialized = false;
        bool m_isFrustumAllowed = true;

        uint64_t m_layersStateHash = 0;

        Memory::UBOManager& m_uboManager;

        SR_UTILS_NS::Vector<SR_UTILS_NS::Pair<Layer, Queue>> m_queues;

        SR_UTILS_NS::SortedVector<SR_GTYPES_NS::Shader*> m_shaders;

        SR_UTILS_NS::Vector<ObjectState> m_objects;
        SR_HTYPES_NS::FastMemoryArray<uint32_t> m_freeObjects;
        SR_HTYPES_NS::FastMemoryArray<uint32_t> m_dirtyObjects;
        SR_HTYPES_NS::FastMemoryArray<uint32_t> m_tempDirtyObjects;

        SR_SRSL_NS::ShaderParams m_cachedShaderParams;

        MeshDrawerPass* m_meshDrawerPass = nullptr;
        RenderContext* m_renderContext = nullptr;
        RenderStrategy* m_renderStrategy = nullptr;
        RenderScene* m_renderScene = nullptr;
        Pipeline* m_pipeline = nullptr;

    };
}

#endif //SR_ENGINE_GRAPHICS_MESH_RENDER_QUEUE_H
