//
// Created by Nariman on 17.05.2026.
//

#include <Graphics/Particles/ParticleUpdater.h>
#include <Graphics/Particles/ParticleSystem.h>
#include <Graphics/Particles/ParticleForceField.h>

namespace SR_GRAPH_NS {
    /// Меньше эмиттеров быстрее обновить в одном потоке, чем раздавать
    static constexpr uint32_t ParticleMinParallelSystems = 4;
    static constexpr uint32_t ParticleMaxWorkers = 3;

    ParticleUpdater::~ParticleUpdater() {
        StopWorkers();
    }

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

    void ParticleUpdater::RegisterForceField(ParticleForceField* pField) {
        for (auto&& pRegistered : m_forceFields) {
            if (pRegistered == pField) {
                return;
            }
        }
        m_forceFields.emplace_back(pField);
    }

    void ParticleUpdater::UnregisterForceField(ParticleForceField* pField) {
        for (uint64_t i = 0; i < m_forceFields.size(); ++i) {
            if (m_forceFields[i] == pField) {
                m_forceFields[i] = m_forceFields.back();
                m_forceFields.pop_back();
                return;
            }
        }
    }

    void ParticleUpdater::Update(float_t deltaTime) {
        SR_TRACY_ZONE;

        if (m_systems.empty()) {
            return;
        }

        if (!m_isWorkersStarted && m_systems.size() >= ParticleMinParallelSystems) {
            StartWorkers();
        }

        m_forceFieldsData.resize(m_forceFields.size());
        for (uint64_t i = 0; i < m_forceFields.size(); ++i) {
            m_forceFields[i]->FillData(m_forceFieldsData[i]);
        }

        for (auto&& pSystem : m_systems) {
            pSystem->PrepareUpdate(deltaTime, &m_forceFieldsData);
        }

        RunPhase(&ParticleSystem::SimulateParticles);

        /// Дочерние эмиттеры читают события родителей, поэтому только после симуляции всех эмиттеров
        for (auto&& pSystem : m_systems) {
            pSystem->EmitSubEmitterParticles();
        }

        RunPhase(&ParticleSystem::PrepareInstances);

        for (auto&& pSystem : m_systems) {
            pSystem->FinishUpdate();
        }
    }

    void ParticleUpdater::RunPhase(Phase phase) {
        SR_TRACY_ZONE;

        const auto jobsCount = static_cast<uint32_t>(m_systems.size());

        if (m_workers.empty() || jobsCount < ParticleMinParallelSystems) {
            for (auto&& pSystem : m_systems) {
                (pSystem->*phase)();
            }
            return;
        }

        {
            std::unique_lock lock(m_mutex);

            /// Поток, проснувшийся к концу прошлой фазы, ещё может разбирать задачи: состояние фазы меняется только без него
            while (m_activeWorkers.load() != 0) {
                lock.unlock();
                std::this_thread::yield();
                lock.lock();
            }

            m_phase = phase;
            m_jobsCount = jobsCount;
            m_nextJob.store(0);
            m_pendingJobs.store(jobsCount);
            ++m_generation;
        }

        m_condition.notify_all();

        ProcessJobs();

        while (m_pendingJobs.load() != 0) {
            std::this_thread::yield();
        }
    }

    void ParticleUpdater::ProcessJobs() {
        while (true) {
            const uint32_t job = m_nextJob.fetch_add(1);
            if (job >= m_jobsCount) {
                return;
            }

            (m_systems[job]->*m_phase)();

            m_pendingJobs.fetch_sub(1);
        }
    }

    void ParticleUpdater::StartWorkers() {
        m_isWorkersStarted = true;

    #ifdef SR_THREADS_ALLOWED
        const uint32_t hardwareThreads = std::thread::hardware_concurrency();
        const uint32_t workersCount = hardwareThreads > 1 ? SR_MIN(hardwareThreads - 1, ParticleMaxWorkers) : 0;

        m_stopWorkers = false;
        m_workerGenerations.resize(workersCount, m_generation);

        for (uint32_t i = 0; i < workersCount; ++i) {
            SR_HTYPES_NS::Thread::Ptr pThread = nullptr;

            if (!SR_HTYPES_NS::Thread::Factory::Instance().Create(pThread, [this, i]() -> bool { return WorkerStep(i); })) {
                SR_ERROR("ParticleUpdater::StartWorkers() : failed to create thread!");
                break;
            }

            pThread->SetName("Particles");
            m_workers.emplace_back(pThread);
        }
    #endif
    }

    void ParticleUpdater::StopWorkers() {
        {
            std::lock_guard lock(m_mutex);
            m_stopWorkers = true;
        }

        m_condition.notify_all();

        for (auto&& pThread : m_workers) {
            pThread->TryJoin();
            pThread->Free();
        }

        m_workers.clear();
        m_workerGenerations.clear();
        m_isWorkersStarted = false;
    }

    bool ParticleUpdater::WorkerStep(uint32_t workerIndex) {
        /// Ожидание с таймаутом: пробуждение, пришедшее до начала ожидания, не теряется навсегда
        static constexpr auto waitTimeout = std::chrono::milliseconds(100);

        {
            std::unique_lock lock(m_mutex);

            m_condition.wait_for(lock, waitTimeout, [this, workerIndex]() {
                return m_stopWorkers || m_generation != m_workerGenerations[workerIndex];
            });

            if (m_stopWorkers) {
                return false;
            }

            if (m_generation == m_workerGenerations[workerIndex]) {
                return true;
            }

            m_workerGenerations[workerIndex] = m_generation;
            m_activeWorkers.fetch_add(1);
        }

        ProcessJobs();

        m_activeWorkers.fetch_sub(1);

        return true;
    }
}
