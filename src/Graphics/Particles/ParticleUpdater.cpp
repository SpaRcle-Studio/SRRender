//
// Created by Nariman on 17.05.2026.
//

#include <Graphics/Particles/ParticleUpdater.h>
#include <Graphics/Particles/ParticleSystem.h>

namespace SR_GRAPH_NS {
    void ParticleUpdater::Register(ParticleSystem* pSystem) {
        for (auto&& pRegistered : m_systems) {
            if (pRegistered == pSystem) {
                return;
            }
        }
        m_systems.emplace_back(pSystem);
    }

    void ParticleUpdater::Unregister(ParticleSystem* pSystem) {
        for (uint64_t i = 0; i < m_systems.size(); ++i) {
            if (m_systems[i] == pSystem) {
                m_systems[i] = m_systems.back();
                m_systems.pop_back();
                return;
            }
        }
    }

    void ParticleUpdater::Update(float_t deltaTime) {
        SR_TRACY_ZONE;

        for (auto&& pSystem : m_systems) {
            pSystem->Simulate(deltaTime);
        }
    }
}
