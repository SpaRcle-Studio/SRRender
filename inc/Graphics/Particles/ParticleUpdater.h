//
// Created by Nariman on 17.05.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_UPDATER_H
#define SR_ENGINE_GRAPHICS_PARTICLE_UPDATER_H

#include <Graphics/stdInclude.h>

namespace SR_GRAPH_NS {
    class ParticleSystem;

    /// Симуляция идёт в обновлении рендер-сцены: инстанс-буферы заполняются в том же потоке, что и отрисовка.
    class SR_GRAPHICS_DLL_API ParticleUpdater final : public SR_UTILS_NS::NonCopyable {
    public:
        void Register(ParticleSystem* pSystem);
        void Unregister(ParticleSystem* pSystem);

        void Update(float_t deltaTime);

    private:
        SR_UTILS_NS::Vector<ParticleSystem*> m_systems;

    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_UPDATER_H
