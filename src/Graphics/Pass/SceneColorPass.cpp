//
// Created by Monika on 22.12.2026.
//

#include <Graphics/Pass/SceneColorPass.h>

#include <Codegen/SceneColorPass.generated.hpp>

namespace SR_GRAPH_NS {
    bool SceneColorPass::Init() {
        SetShader("Engine/Shaders/SceneColor/scene-color.srsl");
        return Super::Init();
    }
}
