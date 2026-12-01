//
// Created by Monika on 05.01.2025.
//

#ifndef SR_GRAPHICS_RENDER_I_RENDERER_H
#define SR_GRAPHICS_RENDER_I_RENDERER_H

#include <Graphics/macros.h>

#include <Utils/Types/RefObject.h>
#include <Utils/TypeTraits/SRClass.h>

namespace SR_GRAPH_NS {
    class RenderScene;

    /// @noCopyable @noMovable
    class SR_GRAPHICS_DLL_API IRenderer : public SR_UTILS_NS::SRClass, public SR_HTYPES_NS::RefObject<IRenderer, SR_UTILS_NS::RefOwnership::External> {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<IRenderer>;

        explicit IRenderer()
            : SR_UTILS_NS::SRClass()
        { }

    public:
        SR_NODISCARD RenderScene* GetRenderScene() const noexcept { return m_renderScene; }

        void SetRenderScene(RenderScene* pRenderScene) noexcept { m_renderScene = pRenderScene; }

        virtual void Clear() { }
        virtual void Init() { }
        virtual void DeInit() { }
        virtual void Prepare() { }
        virtual void PostUpdate() { }
        virtual bool IsEmpty() const noexcept { return true; }

    protected:
        mutable std::recursive_mutex m_mutex;

    private:
        RenderScene* m_renderScene = nullptr;

    };
}

#endif //SR_GRAPHICS_RENDER_I_RENDERER_H
