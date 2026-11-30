//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_RIBBON_H
#define SR_ENGINE_GRAPHICS_PARTICLE_RIBBON_H

#include <Graphics/Particles/ParticleSimulation.h>

namespace SR_GRAPH_NS {
    struct ParticleRibbonPoint {
        SR_MATH_NS::FVector3 position;
        SR_MATH_NS::FVector3 tangent;
        SR_MATH_NS::FVector4 color;
        float_t width = 0.f;
        /// Доля длины ленты от головы (самой молодой точки) до хвоста
        float_t u = 0.f;
        float_t age01 = 0.f;
        float_t frame = 0.f;
        /// С предыдущей точкой сегмент не строится
        bool isRibbonStart = false;
    };

    /// Ленты через частицы эмиттера: частицы с одним ribbonId соединяются по порядку рождения.
    /// Касательная в точке общая для обоих её сегментов, поэтому вершины стыка смещаются поперёк ленты одинаково:
    /// ни щелей, ни перекрытий, которые видны при смешивании по альфе.
    class SR_GRAPHICS_DLL_API ParticleRibbonBuilder final : public SR_UTILS_NS::NonCopyable {
    public:
        /// isLightning - точки ленты в концах сегментов молнии, а не в центрах частиц.
        /// widthOverTrail - множитель ширины по U, случайное значение кривой своё у каждой ленты
        void Build(const ParticleBuffer& particles, bool isLightning, const ParticleMinMaxCurve& widthOverTrail);

        SR_NODISCARD const ParticleRibbonPoint* GetPoints() const noexcept { return m_points.data(); }
        SR_NODISCARD uint32_t GetPointsCount() const noexcept { return m_count; }

    private:
        void AddPoint(const ParticleBuffer& particles, uint32_t index, const SR_MATH_NS::FVector3& position);
        void FinishRibbon(uint32_t first, uint32_t end, const ParticleMinMaxCurve& widthOverTrail, uint32_t ribbonId);

    private:
        SR_UTILS_NS::Vector<ParticleRibbonPoint> m_points;
        SR_UTILS_NS::Vector<uint32_t> m_order;
        uint32_t m_count = 0;

    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_RIBBON_H
