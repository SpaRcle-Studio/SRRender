//
// Created by Monika on 01.12.2026.
//

#include <Graphics/Particles/ParticleRibbon.h>

namespace SR_GRAPH_NS {
    void ParticleRibbonBuilder::Build(const ParticleBuffer& particles, bool isLightning, const ParticleMinMaxCurve& widthOverTrail) {
        SR_TRACY_ZONE;

        m_count = 0;

        const uint32_t count = particles.count;
        if (count == 0) {
            return;
        }

        if (m_order.size() < count) {
            m_order.resize(count);
        }

        /// У каждой ленты молнии на одну точку больше, чем сегментов
        const uint32_t requiredPoints = isLightning ? count * 2 : count;
        if (m_points.size() < requiredPoints) {
            m_points.resize(requiredPoints);
        }

        for (uint32_t i = 0; i < count; ++i) {
            m_order[i] = i;
        }

        const uint32_t* pRibbonIds = particles.ribbonIds.data();
        const uint32_t* pBirths = particles.births.data();

        std::sort(m_order.data(), m_order.data() + count, [pRibbonIds, pBirths](uint32_t left, uint32_t right) {
            if (pRibbonIds[left] != pRibbonIds[right]) {
                return pRibbonIds[left] < pRibbonIds[right];
            }
            return pBirths[left] < pBirths[right];
        });

        const auto addSegmentEnd = [this, &particles](uint32_t index) {
            AddPoint(particles, index, particles.positions[index] + particles.axes[index] * 0.5f);
        };

        uint32_t ribbonFirst = 0;

        for (uint32_t k = 0; k < count; ++k) {
            const uint32_t index = m_order[k];

            if (k > 0 && pRibbonIds[m_order[k - 1]] != pRibbonIds[index]) {
                if (isLightning) {
                    addSegmentEnd(m_order[k - 1]);
                }

                FinishRibbon(ribbonFirst, m_count, widthOverTrail, pRibbonIds[m_order[k - 1]]);
                ribbonFirst = m_count;
            }

            if (isLightning) {
                AddPoint(particles, index, particles.positions[index] - particles.axes[index] * 0.5f);
            }
            else {
                AddPoint(particles, index, particles.positions[index]);
            }
        }

        if (isLightning) {
            addSegmentEnd(m_order[count - 1]);
        }

        FinishRibbon(ribbonFirst, m_count, widthOverTrail, pRibbonIds[m_order[count - 1]]);
    }

    void ParticleRibbonBuilder::AddPoint(const ParticleBuffer& particles, uint32_t index, const SR_MATH_NS::FVector3& position) {
        auto&& point = m_points[m_count++];

        point.position = position;
        point.color = particles.colors[index];
        point.width = particles.sizes[index];
        point.age01 = particles.ages[index] / particles.lifetimes[index];
        point.frame = particles.frames[index];
        point.isRibbonStart = false;
    }

    void ParticleRibbonBuilder::FinishRibbon(uint32_t first, uint32_t end, const ParticleMinMaxCurve& widthOverTrail, uint32_t ribbonId) {
        if (first >= end) {
            return;
        }

        m_points[first].isRibbonStart = true;

        SR_MATH_NS::FVector3 previousTangent(0.f, 1.f, 0.f);
        float_t length = 0.f;

        for (uint32_t k = first; k < end; ++k) {
            auto&& point = m_points[k];

            SR_MATH_NS::FVector3 toPrevious(0.f, 0.f, 0.f);
            SR_MATH_NS::FVector3 toNext(0.f, 0.f, 0.f);

            if (k > first) {
                toPrevious = point.position - m_points[k - 1].position;
                const float_t previousLength = toPrevious.Length();
                length += previousLength;
                toPrevious = previousLength > 1e-6f ? toPrevious / previousLength : SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            }

            if (k + 1 < end) {
                toNext = m_points[k + 1].position - point.position;
                const float_t nextLength = toNext.Length();
                toNext = nextLength > 1e-6f ? toNext / nextLength : SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            }

            /// Биссектриса излома, а не направление на соседей через точку: иначе при разной длине сегментов стык перекашивается
            SR_MATH_NS::FVector3 tangent = toPrevious + toNext;
            const float_t tangentLength = tangent.Length();

            if (tangentLength > 1e-4f) {
                tangent = tangent / tangentLength;
            }
            else if (toNext.Dot(toNext) > 0.f) {
                tangent = toNext;
            }
            else {
                tangent = previousTangent;
            }

            point.tangent = tangent;
            point.u = length;
            previousTangent = tangent;
        }

        const float_t inverseLength = length > 1e-6f ? 1.f / length : 0.f;
        const float_t random01 = ParticleRandom::ToFloat01(ParticleRandom::Hash(ribbonId));

        for (uint32_t k = first; k < end; ++k) {
            auto&& point = m_points[k];
            point.u = (length - point.u) * inverseLength;
            point.width *= SR_MAX(widthOverTrail.Evaluate(point.u, random01), 0.f);
        }
    }
}
