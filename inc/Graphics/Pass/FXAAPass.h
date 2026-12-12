//
// Created by Monika on 13.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_FXAA_PASS_H
#define SR_ENGINE_GRAPHICS_FXAA_PASS_H

#include <Graphics/Pass/PostProcessPass.h>

namespace SR_GRAPH_NS {
    class FXAAPass : public PostProcessPass {
        SR_CLASS()
        using Super = PostProcessPass;
    public:
        using Ptr = SR_HTYPES_NS::Ref<FXAAPass>;

    public:
        bool Init() override;

    };
}

#endif //SR_ENGINE_GRAPHICS_FXAA_PASS_H
