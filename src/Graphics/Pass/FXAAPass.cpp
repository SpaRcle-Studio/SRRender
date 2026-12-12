//
// Created by Monika on 13.12.2026.
//

#include <Graphics/Pass/FXAAPass.h>

#include <Codegen/FXAAPass.generated.hpp>

namespace SR_GRAPH_NS {
    bool FXAAPass::Init() {
        SetShader("Engine/Shaders/FXAA/fxaa.srsl");
        return Super::Init();
    }
}
