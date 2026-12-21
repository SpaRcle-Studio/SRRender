//
// Created by Monika on 16.05.2022.
//

#ifndef SR_ENGINE_RENDERSCENE_H
#define SR_ENGINE_RENDERSCENE_H

#include <Graphics/Render/MeshCluster.h>
#include <Graphics/Render/RenderStrategy.h>
#include <Graphics/Render/FlatCluster.h>
#include <Graphics/GUI/WidgetManager.h>
#include <Graphics/Particles/ParticleUpdater.h>
#include <Graphics/Render/SkyBodies.h>

#include <Utils/Common/NonCopyable.h>
#include <Utils/Common/Subscription.h>
#include <Utils/Types/Bitset.h>
#include <Utils/World/ISceneModule.h>
#include <Utils/World/WorldWind.h>

namespace SR_WORLD_NS {
    class Scene;
}

namespace SR_ANIMATIONS_NS {
    class Skeleton;
}

namespace SR_GTYPES_NS {
    class Camera;
    class IRenderComponent;
    class Shader;
}

namespace SR_GRAPH_NS {
    class IRenderer;
    class RenderStrategy;
    class LightSystem;
    class Window;
    class RenderContext;
    class IRenderTechnique;
    class Pipeline;
    class DebugRenderer;
    class VolumetricClouds;
    class VolumetricFog;

    class SR_GRAPHICS_DLL_API RenderScene : public SR_HTYPES_NS::RefObject<RenderScene>, public SR_UTILS_NS::ISceneModule {
        using Super = SR_HTYPES_NS::RefObject<RenderScene>;
    public:
        using WidgetManagerPtr = GUI::WidgetManager*;
        using WidgetManagers = SR_UTILS_NS::Vector<WidgetManagerPtr>;
        using ScenePtr = SR_HTYPES_NS::Ref<SR_WORLD_NS::Scene>;
        using WindowPtr = SR_HTYPES_NS::Ref<Window>;
        using CameraPtr = SR_HTYPES_NS::Ref<SR_GTYPES_NS::Camera>;
        using PipelinePtr = SR_HTYPES_NS::Ref<Pipeline>;
        using Ptr = SR_HTYPES_NS::Ref<RenderScene>;

        struct CameraInfo {
            CameraPtr pCamera;
        };

    public:
        ParticleUpdater& GetParticleUpdater();
    public:
        explicit RenderScene(const ScenePtr& scene, RenderContext* pContext);
        ~RenderScene() override;

    public:
        void Init();
        void DeInit();

        void Render();

        void Synchronize();

        void OnResize(const SR_MATH_NS::UVector2& size);

        /// Можно вызывать не синхронно
        void SetDirty(const char* pCaller = __builtin_FUNCTION());

        void SetDirtyCameras();

        void SetTechnique(const SR_HTYPES_NS::Ref<IRenderTechnique>& pTechnique);
        void SetTechnique(const SR_UTILS_NS::Path& path);

        void Register(const CameraPtr& pCamera);
        void Register(WidgetManagerPtr pWidgetManager);
        void Register(SR_GTYPES_NS::IRenderComponent* pObject);

        void Remove(const CameraPtr& pCamera);
        void Remove(WidgetManagerPtr pWidgetManager);
        void Remove(SR_GTYPES_NS::IRenderComponent* pObject);

        void ReRegister(const RenderObjectRegistrationInfo& info);

        void SetOverlayEnabled(bool enabled);
        void SetCurrentSkeleton(SR_ANIMATIONS_NS::Skeleton* pSkeleton) { m_currentSkeleton = pSkeleton;}

        void ForEachTechnique(const SR_HTYPES_NS::Function<void(IRenderTechnique*)>& callback);

        template<typename T> SR_HTYPES_NS::Ref<T> AddRenderer() {
            SR_TRACY_ZONE;
            return AddRenderer(T::GetClassStaticName()).template StaticCast<T>();
        }

        template<typename T> SR_NODISCARD T* GetRenderer() const {
            SR_TRACY_ZONE;
            return static_cast<T*>(GetRenderer(T::GetClassStaticName()));
        }

        SR_NODISCARD IRenderer* GetRenderer(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD bool IsDirty() const noexcept;
        SR_NODISCARD bool IsEmpty() const;
        SR_NODISCARD bool IsOverlayEnabled() const;
        SR_NODISCARD RenderContext* GetContext() const;
        SR_NODISCARD LightSystem* GetLightSystem() const { return m_lightSystem; }
        SR_NODISCARD VolumetricClouds* GetVolumetricClouds() const { return m_volumetricClouds; }
        void SetVolumetricClouds(VolumetricClouds* pClouds) { m_volumetricClouds = pClouds; }
        SR_NODISCARD VolumetricFog* GetVolumetricFog() const { return m_volumetricFog; }
        void SetVolumetricFog(VolumetricFog* pFog) { m_volumetricFog = pFog; }
        /// Параметры формы мира для шейдеров (WORLD_SHAPE) относительно точки наблюдения
        SR_NODISCARD SR_MATH_NS::FVector4 GetWorldShapeParams(const SR_MATH_NS::FVector3& viewPosition) const;
        /// Абсолютное начало координат для шейдеров (WORLD_ORIGIN), без FloatingOrigin - ноль
        SR_NODISCARD SR_MATH_NS::FVector3 GetWorldOrigin() const;
        /// Поворот неба для шейдеров (SKY_ROTATION), без CelestialSystem - нулевой кватернион (без поворота)
        SR_NODISCARD SR_MATH_NS::FVector4 GetSkyRotation() const;
        /// Дальние небесные тела для неба, обновляются раз в кадр в Update
        SR_NODISCARD const SkyBodies& GetSkyBodies() const noexcept { return m_skyBodies; }
        /// Time::Clock() на начало Update: TIME одинаков во всех проходах кадра, иначе сравнение глубины на равенство
        /// после предварительного прохода расходится у анимированных в вершинном шейдере объектов
        SR_NODISCARD uint64_t GetFrameClock() const noexcept { return m_frameClock; }
        /// Номер кадра, растёт на 1 в начале каждого Update (до обновления uniform'ов техник)
        SR_NODISCARD uint64_t GetFrameNumber() const noexcept { return m_frameNumber; }
        /// Векторы движения включены (ActiveGraphicsSettings::motionVectors с post process): объекты и камеры ведут историю кадров
        SR_NODISCARD bool IsMotionVectorsEnabled() const noexcept { return m_isMotionVectorsEnabled; }
        /// Матрица объекта изменилась: снимок для векторов движения в следующем Update. Удалить до уничтожения объекта
        void QueueMotionHistory(SR_GTYPES_NS::IRenderComponent* pObject);
        void RemoveMotionHistory(SR_GTYPES_NS::IRenderComponent* pObject);
        /// Ветер кадра (WorldWind), берётся на начало Update
        SR_NODISCARD const SR_UTILS_NS::WindState& GetWind() const noexcept { return m_wind; }
        void UseWindUniforms(SR_GTYPES_NS::Shader& shader) const;
        SR_NODISCARD SR_ANIMATIONS_NS::Skeleton* GetCurrentSkeleton() const { return m_currentSkeleton; }
        SR_NODISCARD const RenderScene::PipelinePtr& GetPipelineRef() const;
        SR_NODISCARD const RenderScene::PipelinePtr& GetPipeline() const;
        SR_NODISCARD RenderScene::PipelinePtr GetPipeline();
        SR_NODISCARD WindowPtr GetWindow() const;
        SR_NODISCARD const WidgetManagers& GetWidgetManagers() const;
        SR_NODISCARD CameraPtr GetMainCamera() const;
        /// Главная камера без учёта редакторных (GetMainCamera отдаёт редакторную, если она есть)
        SR_NODISCARD CameraPtr GetGameCamera() const;
        SR_NODISCARD RenderStrategy* GetRenderStrategy() { return m_renderStrategy.Get(); }
        SR_NODISCARD CameraPtr GetFirstOffScreenCamera() const;
        SR_NODISCARD SR_MATH_NS::UVector2 GetSurfaceSize() const;
        SR_NODISCARD const SR_UTILS_NS::Vector<CameraInfo>& GetCameras() { return m_cameras; }
        SR_NODISCARD CameraPtr GetCameraByIndex(uint32_t index) const;

        static void RenderBlackScreen(Pipeline* pPipeline, bool randomColor);

    private:
        SR_HTYPES_NS::Ref<IRenderer> AddRenderer(SR_UTILS_NS::StringAtom name);
        void SetObjectMaterial(SR_GTYPES_NS::IRenderComponent* pObject);

        void SortCameras();

        void UpdateWorldParams();

        void PrepareFrame();
        void Overlay();
        void PrepareRender();
        void Build();
        void Update();
        void PostUpdate();

    private:
        SR_UTILS_NS::Subscription m_onResourceReloaded;
        SR_HTYPES_NS::Ref<RenderStrategy> m_renderStrategy;

        SR_ANIMATIONS_NS::Skeleton* m_currentSkeleton = nullptr;

        LightSystem* m_lightSystem = nullptr;
        VolumetricClouds* m_volumetricClouds = nullptr;
        VolumetricFog* m_volumetricFog = nullptr;
        SkyBodies m_skyBodies;
        CameraPtr m_mainCamera;

        SR_UTILS_NS::Vector<CameraPtr> m_editorCameras;
        SR_UTILS_NS::Vector<CameraPtr> m_offScreenCameras;

        SR_UTILS_NS::Vector<CameraInfo> m_cameras;

        WidgetManagers m_widgetManagers;

        ScenePtr m_scene;

        SR_UTILS_NS::Vector<SR_HTYPES_NS::Ref<IRenderer>> m_renderers;
        SR_HTYPES_NS::Ref<IRenderTechnique> m_technique;
        RenderContext* m_context = nullptr;

        SR_MATH_NS::UVector2 m_surfaceSize;

        SR_UTILS_NS::Bitset<16> m_dirtyFrames;

        bool m_dirtyCameras = true;
        bool m_hasDrawData  = false;
        bool m_bOverlay     = false;

        /// Параметры мира для uniform'ов действуют только внутри Render: между кадрами сцена меняется
        bool m_isWorldParamsCached = false;
        mutable bool m_hasWorldShapeParams = false;
        mutable SR_MATH_NS::FVector3 m_worldShapeViewPosition;
        mutable SR_MATH_NS::FVector4 m_worldShapeParams;
        SR_MATH_NS::FVector3 m_worldOrigin;
        SR_MATH_NS::FVector4 m_skyRotation;

        uint64_t m_frameClock = 0;
        uint64_t m_frameNumber = 0;
        bool m_isMotionVectorsEnabled = false;
        SR_UTILS_NS::Vector<SR_GTYPES_NS::IRenderComponent*> m_motionHistoryQueue;
        SR_UTILS_NS::WindState m_wind;
        SR_UTILS_NS::WindState m_previousWind;

        ParticleUpdater m_particleUpdater;

    };
}

#define SR_RENDER_TECHNIQUES_CALL(FunctionName, ...)                        \
    for (auto&& pCamera : m_offScreenCameras) {                             \
        if (!pCamera) { continue; }                                         \
        if (auto&& pRenderTechnique = pCamera->GetRenderTechnique()) {      \
            pRenderTechnique->FunctionName(##__VA_ARGS__);                  \
        }                                                                   \
    }                                                                       \
    if (m_mainCamera) {                                                     \
        if (auto&& pRenderTechnique = m_mainCamera->GetRenderTechnique()) { \
            pRenderTechnique->FunctionName(##__VA_ARGS__);                  \
        }                                                                   \
    }                                                                       \
    if (m_technique) {                                                      \
        m_technique->FunctionName(##__VA_ARGS__);                           \
    }                                                                       \

#define SR_RENDER_TECHNIQUES_RETURN_CALL(FunctionName, ...)                 \
    for (auto&& pCamera : m_offScreenCameras) {                             \
        if (!pCamera) { continue; }                                         \
        if (auto&& pRenderTechnique = pCamera->GetRenderTechnique()) {      \
            m_hasDrawData |= pRenderTechnique->FunctionName(##__VA_ARGS__); \
        }                                                                   \
    }                                                                       \
    if (m_mainCamera) {                                                     \
        if (auto&& pRenderTechnique = m_mainCamera->GetRenderTechnique()) { \
            m_hasDrawData |= pRenderTechnique->FunctionName(##__VA_ARGS__); \
        }                                                                   \
    }                                                                       \
    if (m_technique) {                                                      \
        m_hasDrawData |= m_technique->FunctionName(##__VA_ARGS__);          \
    }                                                                       \

#endif //SR_ENGINE_RENDERSCENE_H
