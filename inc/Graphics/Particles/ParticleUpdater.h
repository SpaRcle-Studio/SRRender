//
// Created by Nariman on 17.05.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_UPDATER_H
#define SR_ENGINE_GRAPHICS_PARTICLE_UPDATER_H

#include <Graphics/Particles/ParticleSimulation.h>

#include <Utils/Types/Thread.h>

namespace SR_GRAPH_NS {
    class ParticleSystem;
    class ParticleForceField;

    /// Симуляция идёт в обновлении рендер-сцены: инстанс-буферы заполняются в том же потоке, что и отрисовка.
    /// Симуляция и заполнение инстансов разных эмиттеров независимы и раздаются рабочим потокам,
    /// всё, что трогает рендер, сцену и другие эмиттеры, выполняется в вызывающем потоке.
    class SR_GRAPHICS_DLL_API ParticleUpdater final : public SR_UTILS_NS::NonCopyable {
        using Phase = void(ParticleSystem::*)();
    public:
        ~ParticleUpdater() override;

    public:
        void Register(ParticleSystem* pSystem);
        void Unregister(ParticleSystem* pSystem);

        void RegisterForceField(ParticleForceField* pField);
        void UnregisterForceField(ParticleForceField* pField);

        void Update(float_t deltaTime);

    private:
        void RunPhase(Phase phase);
        void ProcessJobs();

        void StartWorkers();
        void StopWorkers();
        SR_NODISCARD bool WorkerStep(uint32_t workerIndex);

    private:
        SR_UTILS_NS::Vector<ParticleSystem*> m_systems;
        SR_UTILS_NS::Vector<ParticleForceField*> m_forceFields;
        /// Поля текущего кадра: рабочие потоки читают их, не обращаясь к компонентам
        SR_UTILS_NS::Vector<ParticleForceFieldData> m_forceFieldsData;

        SR_UTILS_NS::Vector<SR_HTYPES_NS::Thread::Ptr> m_workers;
        SR_UTILS_NS::Vector<uint64_t> m_workerGenerations;
        bool m_isWorkersStarted = false;

        std::mutex m_mutex;
        std::condition_variable m_condition;
        /// Меняются только под m_mutex и когда ни один рабочий поток не выполняет задачи
        Phase m_phase = nullptr;
        uint32_t m_jobsCount = 0;
        uint64_t m_generation = 0;
        bool m_stopWorkers = false;

        std::atomic<uint32_t> m_nextJob = 0;
        std::atomic<uint32_t> m_pendingJobs = 0;
        std::atomic<uint32_t> m_activeWorkers = 0;

    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_UPDATER_H
