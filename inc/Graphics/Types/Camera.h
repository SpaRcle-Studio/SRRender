//
// Created by Nikita on 18.11.2020.
//

#ifndef SR_ENGINE_CAMERA_H
#define SR_ENGINE_CAMERA_H

#include <Graphics/Utils/Frustum.h>
#include <Graphics/Utils/CameraRenderParameters.h>

#include <Utils/ECS/Component.h>
#include <Utils/Math/Vector3.h>
#include <Utils/FileSystem/Path.h>
#include <Utils/Math/Rect.h>
#include <Utils/Math/Matrix4x4.h>
#include <Utils/Common/SubscriptionHolder.h>

namespace SR_GRAPH_NS {
    class Window;
    class IRenderTechnique;
    class RenderScene;
    struct RenderTechniqueData;
}

namespace SR_GTYPES_NS {
    SR_ENUM_NS_CLASS_T(CameraType, uint8_t,
        Main,
        Editor,
        EditorPrefab
    );

    /// @category(Render)
    class SR_GRAPHICS_DLL_API Camera : public SR_UTILS_NS::Component {
        SR_CLASS()
        struct RenderTechniqueInfo {
            SR_UTILS_NS::Path path;
            SR_HTYPES_NS::Ref<SR_GRAPH_NS::IRenderTechnique> pTechnique;
        };
        struct MotionState {
            SR_MATH_NS::Matrix4x4 viewTranslate;
            SR_MATH_NS::Matrix4x4 projection;
            SR_MATH_NS::FVector3 position;
            SR_MATH_NS::FVector3 worldOrigin;
        };
        using RenderScenePtr = SR_HTYPES_NS::Ref<RenderScene>;
        using Super = SR_UTILS_NS::Component;
    public:
        using Ptr = SR_HTYPES_NS::Ref<Camera>;

    public:
        Camera();
        ~Camera() override;

    public:
        void Start() override;
        void OnMatrixDirty() override;
        void OnAttached() override;
        void UpdateProjection(uint32_t w, uint32_t h);
        void Update(float_t dt) override;
        void SetFixedSize(const SR_UTILS_NS::Optional<SR_MATH_NS::UVector2>& size);

    public:
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::Matrix4x4& GetView() const noexcept { return m_viewMat; }
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::Matrix4x4& GetOrthogonal() const noexcept { return m_orthogonal; }
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::Matrix4x4& GetPixelOrthogonal() const noexcept { return m_pixelOrthogonal; }
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::Matrix4x4& GetViewTranslate() const noexcept { return m_viewTranslateMat; }
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::Matrix4x4& GetProjection() const noexcept { return m_projection; }
        /// Проекция геометрии кадра сцены: GetProjection со сдвигом джиттера (UpdateProjectionJitter)
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::Matrix4x4& GetRenderProjection() const noexcept { return m_renderProjection; }
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::Matrix4x4& GetProjectionNoFOV() const noexcept { return m_projectionNoFOV; }
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::Quaternion& GetRotation() const noexcept { return m_rotation; }
        SR_NODISCARD SR_MATH_NS::FVector3 GetViewPosition() const;
        SR_NODISCARD SR_MATH_NS::FVector3 GetCameraEye() const;
        SR_NODISCARD SR_MATH_NS::FVector3 GetCameraDir() const;
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::FVector3& GetPosition() const { return m_position; }
        SR_NODISCARD SR_FORCE_INLINE float_t GetFar() const { return m_far; }
        SR_NODISCARD SR_FORCE_INLINE float_t GetNear() const { return m_near; }
        SR_NODISCARD SR_FORCE_INLINE float_t GetFOV() const { return m_FOV; }
        SR_NODISCARD SR_FORCE_INLINE float_t GetAspect() const { return m_aspect; }
        SR_NODISCARD SR_FORCE_INLINE int32_t GetPriority() const { return m_priority; }
        SR_NODISCARD SR_FORCE_INLINE const SR_MATH_NS::UVector2& GetViewportSize() const { return m_viewportSizeInternal; }
        SR_NODISCARD SR_MATH_NS::FRect GetViewportRect() const;

        SR_NODISCARD const SR_MATH_NS::Matrix4x4& GetInverseProjection() const;
        SR_NODISCARD const SR_MATH_NS::Matrix4x4& GetInverseViewTranslate() const;

        SR_NODISCARD bool IsEditorCamera() const;
        SR_NODISCARD bool IsCameraActive() const;
        /// Reverse-Z конвейера: проекция бесконечная, ближняя плоскость в глубине 1, far - только отсечение
        SR_NODISCARD bool IsReverseDepth() const noexcept { return m_reverseDepth; }
        SR_NODISCARD CameraType GetCameraType() const { return m_type; }
        SR_NODISCARD const SR_MATH_NS::FVector3& GetViewDirection() const;
        SR_NODISCARD SR_MATH_NS::FVector3 GetViewDirection(const SR_MATH_NS::FVector3& pos) const noexcept;

        SR_NODISCARD IRenderTechnique* GetRenderTechnique();
        SR_NODISCARD RenderScenePtr GetRenderScene() const;
        SR_NODISCARD RenderScenePtr TryGetRenderScene() const;
        SR_NODISCARD const SR_UTILS_NS::Path& GetRenderTechniquePath() const;

        SR_NODISCARD virtual SR_MATH_NS::FPoint GetMousePos() const;

        SR_NODISCARD float_t CalculateScreenFactor(const SR_MATH_NS::Matrix4x4& modelMatrix, float_t sizeClipSpace, bool orthogonal) const;
        SR_NODISCARD float_t CalculateScreenFactor(const SR_MATH_NS::Matrix4x4& modelMatrix, const SR_MATH_NS::Matrix4x4& viewMatrix, float_t sizeClipSpace, bool orthogonal) const;

        SR_NODISCARD SR_MATH_NS::Ray GetScreenRay(const SR_MATH_NS::FPoint& screenPos, bool orthogonal) const;
        SR_NODISCARD SR_MATH_NS::Ray GetScreenRay(float_t x, float_t y, bool orthogonal) const;
        SR_NODISCARD SR_MATH_NS::FVector3 ScreenToWorldPoint(const SR_MATH_NS::FVector3& screenPos) const;
        SR_NODISCARD SR_MATH_NS::FVector3 ScreenToWorldPoint(const SR_MATH_NS::FVector2& screenPos) const;
        SR_NODISCARD SR_MATH_NS::FVector3 ScreenToWorldPoint(const SR_MATH_NS::FVector2& screenPos, float_t depth) const;
        SR_NODISCARD const Frustum& GetFrustum() const { return m_frustum; }
        SR_NODISCARD const CameraRenderParameters& GetRenderParameters() const { return m_renderParameters; }

        /// Запоминает камеру кадра для векторов движения; вызывается раз за кадр до обновления uniform'ов.
        /// Пропущенный кадр сбрасывает историю: прошлым становится текущий
        void UpdateMotionHistory(uint64_t frame, const SR_MATH_NS::FVector3& worldOrigin);
        SR_NODISCARD const SR_MATH_NS::Matrix4x4& GetPreviousViewTranslate() const noexcept { return m_previousMotion.viewTranslate; }
        SR_NODISCARD const SR_MATH_NS::Matrix4x4& GetPreviousProjection() const noexcept { return m_previousMotion.projection; }
        /// Прошлая проекция со сдвигом текущего джиттера: в векторе между ней и GetRenderProjection джиттер сокращается
        SR_NODISCARD const SR_MATH_NS::Matrix4x4& GetRenderPreviousProjection() const noexcept { return m_renderPreviousProjection; }
        SR_NODISCARD const SR_MATH_NS::FVector3& GetPreviousWorldOrigin() const noexcept { return m_previousMotion.worldOrigin; }
        /// Перенос камеры с прошлого кадра в абсолютных координатах (с учётом сдвига FloatingOrigin)
        SR_NODISCARD SR_MATH_NS::FVector3 GetMotionOffset() const noexcept;
        /// Кадр без истории: векторы движения нулевые, временным эффектам нужно забыть прошлые кадры.
        /// Ставится сам для первого кадра камеры (в том числе после смены главной камеры) и ResetMotionHistory
        SR_NODISCARD bool IsMotionHistoryReset() const noexcept { return m_isMotionHistoryReset; }
        /// Разрыв картинки: телепорт, смена сцены, катсцена. Действует на следующий кадр
        /// @method
        void ResetMotionHistory();

        /// Субпиксельный сдвиг кадра для временного сглаживания, раз за кадр после UpdateMotionHistory.
        /// Halton(2, 3) с периодом jitterPeriod кадров, ±0.5 пикселя буфера сцены (вьюпорт × renderScale × screenScale)
        void UpdateProjectionJitter(uint64_t frame, bool enabled, float_t renderScale, uint32_t jitterPeriod);
        /// Сдвиг текущего кадра в пикселях буфера сцены, оси как у uv
        SR_NODISCARD const SR_MATH_NS::FVector2& GetProjectionJitter() const noexcept { return m_projectionJitter; }
        /// Тот же сдвиг в NDC: в пиксели переводится по размеру буфера, в который рисует проекция
        SR_NODISCARD const SR_MATH_NS::FVector2& GetProjectionJitterNDC() const noexcept { return m_projectionJitterNDC; }

        void SetFar(float_t value);
        void SetNear(float_t value);
        void SetFOV(float_t value);
        void SetPriority(int32_t priority);
        void SetCameraType(CameraType type);

        void SetRenderTechnique(const SR_UTILS_NS::Path& path);
        void SetViewportRect(const SR_UTILS_NS::Optional<SR_MATH_NS::FRect>& rect) { m_viewportRect = rect; }
        void SetRenderParameters(const CameraRenderParameters& parameters);

        SR_NODISCARD const RenderTechniqueData& GetRenderTechniqueData() const;

    protected:
        void UpdateProjectionInternal(bool nonResized);
        void OnResizedInternal();

        void UpdateView() noexcept;

        void OnDestroy() override;
        void OnEnable() override;
        void OnDisable() override;

    private:
        void RemoveTechnique();
        void UpdateRenderProjection();
        SR_NODISCARD bool QueryReverseDepth() const;
        SR_NODISCARD static float_t Halton(uint32_t index, uint32_t base);

    private:
        /// @property @onChanged(RemoveTechnique)
        CameraType m_type = CameraType::Main;
        /** >= 0 - одна главная камера, < 0 - закадровые камеры, которые рендерятся в RenderTexture.
         * Выбирается та камера, что ближе к нулю */
        /// @property @setter(SetPriority) @onChanged(RemoveTechnique)
        int32_t m_priority = 0;

        /// @property @setter(SetFar)
        float_t m_far = 750.f;
        /// @property @setter(SetNear)
        float_t m_near = 0.25f;
        /// @property @setter(SetFOV)
        float_t m_FOV = 60.f;

        /// @virtualProperty(renderTechnique) @getter(GetRenderTechniquePath) @setter(SetRenderTechnique)
        /// @customArgs(pick: enabled, filter name: Render Techniques, relative: resources)
        /// @customArg(filter value: srtech,srptech)
        SR_VIRTUAL_PROPERTY

        /// @virtualProperty(renderTechniqueInfo) @readOnly @dontSave
        /// @getter(GetRenderTechniqueData)
        SR_VIRTUAL_PROPERTY

        /// @property @onChanged(RemoveTechnique)
        CameraRenderParameters m_renderParameters;

        /// @property @group(Screen) @onChanged(OnResizedInternal)
        bool m_useFixedSize = false;
        /// @property @group(Screen) @onChanged(OnResizedInternal)
        SR_MATH_NS::UVector2 m_fixedSize;

    private:
        float_t m_aspect = 1.f;
        bool m_hasErrors = false;
        bool m_isRegistered = false;
        bool m_reverseDepth = false;

        SR_UTILS_NS::Subscription m_onRenderSettingsChanged;

        SR_MATH_NS::Matrix4x4 m_projection;
        SR_MATH_NS::Matrix4x4 m_renderProjection;
        SR_MATH_NS::Matrix4x4 m_renderPreviousProjection;
        SR_MATH_NS::Matrix4x4 m_cullingProjection;
        SR_MATH_NS::Matrix4x4 m_projectionNoFOV;
        SR_MATH_NS::Matrix4x4 m_viewTranslateMat;
        SR_MATH_NS::Matrix4x4 m_viewMat;
        SR_MATH_NS::Matrix4x4 m_orthogonal;
        SR_MATH_NS::Matrix4x4 m_pixelOrthogonal;

        bool m_isDisabledByEditor = false;

        mutable bool m_isInverseDirty = true;
        mutable SR_MATH_NS::Matrix4x4 m_inverseProjection;
        mutable SR_MATH_NS::Matrix4x4 m_inverseViewTranslate;

        Frustum m_frustum;

        SR_UTILS_NS::Optional<SR_MATH_NS::FRect> m_viewportRect;

        SR_MATH_NS::Quaternion m_rotation;

        SR_MATH_NS::FVector3 m_viewDirection;
        SR_MATH_NS::FVector3 m_position;
        SR_MATH_NS::UVector2 m_viewportSize;
        SR_MATH_NS::UVector2 m_viewportSizeInternal;

        RenderTechniqueInfo m_renderTechnique = { };

        MotionState m_currentMotion;
        MotionState m_previousMotion;
        uint64_t m_motionFrame = 0;
        bool m_isMotionHistoryReset = true;
        bool m_isMotionHistoryResetRequested = false;

        SR_MATH_NS::FVector2 m_projectionJitter;
        SR_MATH_NS::FVector2 m_projectionJitterNDC;

    };
}

#endif //SR_ENGINE_CAMERA_H
