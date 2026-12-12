//
// Created by Monika on 01.08.2022.
//

#ifndef SR_ENGINE_GRAPHICS_CANVAS_H
#define SR_ENGINE_GRAPHICS_CANVAS_H

#include <Graphics/stdInclude.h>

#include <Utils/UI/UIComponent.h>
#include <Utils/Input/PointerInput.h>
#include <Utils/ECS/EntityRef.h>
#include <Utils/Math/Rect.h>
#include <Utils/Math/PhysicalUnit.h>

namespace SR_GRAPH_NS {
    class RenderContext;
    class RenderScene;
    class Window;
}

namespace SR_GTYPES_NS {
    class Camera;
}

namespace SR_WORLD_NS {
    class Scene;
}

namespace SR_GRAPH_UI_NS {
    SR_ENUM_NS_CLASS_T(CanvasScaleMode, uint8_t,
        ConstantPixelSize,
        ScaleWithScreenSize,
        ConstantPhysicalSize
    )

    SR_ENUM_NS_CLASS_T(CanvasScreenMatchMode, uint8_t,
        MatchWidthOrHeight,
        Expand,
        Shrink
    )

    /// @category(UI)
    class SR_GRAPHICS_DLL_API Canvas : public SR_UTILS_NS::UIComponent {
        SR_CLASS()

    public:
        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }
        SR_NODISCARD SR_MATH_NS::UVector2 GetSize() const noexcept { return m_size; }
        SR_NODISCARD float_t GetScaleFactor() const noexcept { return m_scaleFactor; }

        void OnAttached() override;
        void PrepareUIInput() override;

        void SetViewportRect(const SR_MATH_NS::FRect& rect);
        void SetScaleFactor(float_t scaleFactor);
        SR_NODISCARD const SR_MATH_NS::FRect& GetViewportRect() const noexcept { return m_viewportRect; }

        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector2 ScreenToCanvasSpace(const SR_MATH_NS::FVector2& screenPosition) const;
        SR_NODISCARD SR_MATH_NS::FVector2 ClientToCanvasSpace(const SR_MATH_NS::FVector2& clientPosition) const;
        SR_NODISCARD SR_MATH_NS::FVector2 PointerToCanvasSpace(const SR_UTILS_NS::PointerEvent& event) const;
        SR_NODISCARD bool ContainsPointer(const SR_UTILS_NS::TransformRect& rect, const SR_UTILS_NS::PointerEvent& event) const;
        SR_NODISCARD bool ContainsPointerViewport(const SR_UTILS_NS::PointerEvent& event) const;
        SR_NODISCARD bool ContainsScreenPoint(const SR_UTILS_NS::TransformRect& rect, const SR_MATH_NS::FVector2& screenPosition) const;
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector2 CanvasToLayoutPoint(const SR_UTILS_NS::TransformRect& rect, const SR_MATH_NS::FVector2& canvasPosition) const;
        SR_NODISCARD SR_MATH_NS::FRect LayoutToCanvasRect(const SR_MATH_NS::FRect& layoutRect) const;
        SR_NODISCARD float_t GetReferencePixelsPerUnit() const noexcept { return m_referencePixelsPerUnit; }
        void SetPreviewViewportSize(const SR_MATH_NS::UVector2& size) { m_previewViewportSize = size; m_dirty = true; }

        SR_NODISCARD SR_GTYPES_NS::Camera* GetCamera() const noexcept;
        SR_NODISCARD Window* GetWindow() const noexcept;

    private:
        void PreparePointerQuery(const SR_UTILS_NS::PointerEvent& event) const;

        mutable bool m_pointerQueryValid = false;
        mutable bool m_pointerInViewport = false;
        mutable uint64_t m_pointerRevision = 0;
        mutable SR_UTILS_NS::PointerSpace m_pointerSpace = SR_UTILS_NS::PointerSpace::Screen;
        mutable SR_MATH_NS::FVector2 m_pointerPosition;
        mutable SR_MATH_NS::FVector2 m_pointerCanvasPosition;
        SR_HTYPES_NS::Ref<SR_GTYPES_NS::Camera> m_camera;
        SR_MATH_NS::FRect m_viewportRect;
        SR_MATH_NS::IVector2 m_inputClientOrigin;
        bool m_inputWindowAvailable = false;
        float_t m_scaleFactor = 1.f;
        float_t m_referencePixelsPerUnit = 100.f;
        bool m_dirty = true;
        bool m_hadScaler = false;

        SR_MATH_NS::UVector2 m_size;
        /// @property @readOnly @dontSave
        SR_MATH_NS::UVector2 m_previewViewportSize;
        SR_HTYPES_NS::Ref<RenderScene> m_renderScene;

    };

    /// @category(UI)
    class SR_GRAPHICS_DLL_API CanvasScaler : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;
    public:
        void OnPostLoad() override;
        void SetScaleDirty();
        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }
        SR_NODISCARD float_t CalculateScaleFactor(const Canvas& canvas) const;
        SR_NODISCARD float_t CalculateScaleFactorForViewport(const SR_MATH_NS::FVector2& screenSize, float_t dpi) const;
        SR_NODISCARD float_t GetReferencePixelsPerUnit() const noexcept { return m_referencePixelsPerUnit; }
        SR_NODISCARD float_t CalculateReferencePixelsPerUnit() const;

    private:
        mutable bool m_scaleDirty = true;
        mutable SR_MATH_NS::FVector2 m_cachedScreenSize;
        mutable float_t m_cachedDPI = -1.f;
        mutable float_t m_cachedScaleFactor = 1.f;
        /// @property @onChanged(SetScaleDirty)
        CanvasScaleMode m_scaleMode = CanvasScaleMode::ConstantPixelSize;

        /// @property @onChanged(SetScaleDirty) @condition(This.m_scaleMode == CanvasScaleMode::ConstantPixelSize) @drag(0.1f) @tooltip(Размеры в логических пикселях: умножаются на масштаб экрана системы)
        float_t m_scaleFactor = 1.f;

        /// @property @onChanged(SetScaleDirty) @condition(This.m_scaleMode == CanvasScaleMode::ScaleWithScreenSize)
        SR_MATH_NS::UVector2 m_referenceResolution = SR_MATH_NS::UVector2(800, 600);
        /// @property @onChanged(SetScaleDirty) @condition(This.m_scaleMode == CanvasScaleMode::ScaleWithScreenSize)
        CanvasScreenMatchMode m_screenMatchMode = CanvasScreenMatchMode::MatchWidthOrHeight;
        /// @property @onChanged(SetScaleDirty) @condition(This.m_scaleMode == CanvasScaleMode::ScaleWithScreenSize && This.m_screenMatchMode == CanvasScreenMatchMode::MatchWidthOrHeight)
        /// @range(0.f, 1.f) @drag(0.1f)
        float_t m_match = 0.f;

        /// @property @onChanged(SetScaleDirty) @condition(This.m_scaleMode == CanvasScaleMode::ConstantPhysicalSize)
        SR_MATH_NS::PhysicalUnit m_physicalUnit = SR_MATH_NS::PhysicalUnit::Points;
        /// @property @onChanged(SetScaleDirty) @condition(This.m_scaleMode == CanvasScaleMode::ConstantPhysicalSize)
        float_t m_fallbackScreenDPI = 96.f;
        /// @property @onChanged(SetScaleDirty) @condition(This.m_scaleMode == CanvasScaleMode::ConstantPhysicalSize)
        float_t m_defaultSpriteDPI = 96.f;

        /// @property @onChanged(SetScaleDirty) @range(0.1f, std::numeric_limits<float_t>::max())
        float_t m_referencePixelsPerUnit = 100.f;

    };

    class SR_GRAPHICS_DLL_API IFindCanvasOwner {
    public:
        SR_NODISCARD SR_GRAPH_NS::UI::Canvas* FindCanvas(const SR_UTILS_NS::SceneObject* pSO);

    private:
        SR_UTILS_NS::EntityRef<SR_GRAPH_NS::UI::Canvas> m_canvas;
        const SR_UTILS_NS::SceneObject* m_pCanvasSearchRoot = nullptr;
        const SR_WORLD_NS::Scene* m_pCanvasSearchScene = nullptr;
        uint64_t m_canvasSearchRevision = 0;
        uint64_t m_canvasSearchHierarchyRevision = 0;

    };
}

#endif //SR_ENGINE_GRAPHICS_CANVAS_H
