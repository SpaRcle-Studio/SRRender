//
// Created by Monika on 22.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_SCENE_COLOR_PASS_H
#define SR_ENGINE_GRAPHICS_SCENE_COLOR_PASS_H

#include <Graphics/Pass/PostProcessPass.h>

namespace SR_GRAPH_NS {
    /// HDR-кадр сцены в её разрешении: цвет Offscreen со SSAO, SSR, объёмными эффектами и буфером полупрозрачных
    /// объектов (SceneColor/scene-color.srsl). Есть только при временном сглаживании: тогда post-process читает
    /// собранный кадр, а не собирает его сам.
    class SceneColorPass : public PostProcessPass {
        SR_CLASS()
        using Super = PostProcessPass;
    public:
        using Ptr = SR_HTYPES_NS::Ref<SceneColorPass>;

    public:
        bool Init() override;

    };
}

#endif //SR_ENGINE_GRAPHICS_SCENE_COLOR_PASS_H
