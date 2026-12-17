//
// Created by Monika on 17.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_GRID_MESH_H
#define SR_ENGINE_GRAPHICS_GRID_MESH_H

#include <Graphics/Types/Geometry/ProceduralMesh.h>

#include <Utils/ECS/Component.h>

namespace SR_GTYPES_NS {
    /// Поверхность, натянутая на сетку точек: строки и столбцы. Рисует её ProceduralMesh того же объекта. Точки меняются
    /// сразу, меш - только по Build, нормали он считает сам: Cross направления на следующую строку и на следующий столбец.
    /// Совпадающие точки соседних строк - резкое ребро: нормали по его сторонам не сглаживаются.
    /// @category(Render)
    class SR_GRAPHICS_DLL_API GridMesh final : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;

        struct Point {
            SR_MATH_NS::FVector3 position;
            SR_MATH_NS::FVector2 uv;
        };

    public:
        /// Прежние точки сбрасываются в ноль
        /// @method
        void SetSize(int32_t rows, int32_t columns);

        /// Вставляет count строк перед row, они повторяют строку row
        /// @method
        void InsertRows(int32_t row, int32_t count);
        /// @method
        void RemoveRows(int32_t row, int32_t count);

        /// @method @evaluate
        SR_NODISCARD int32_t GetRowsCount() const;
        /// @method @evaluate
        SR_NODISCARD int32_t GetColumnsCount() const;

        /// @method
        void SetPoint(int32_t row, int32_t column, const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector2& uv);
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetPoint(int32_t row, int32_t column) const;

        /// @method
        void Build();

    private:
        SR_NODISCARD bool IsValidRows(int32_t row, int32_t count) const;
        SR_NODISCARD SR_MATH_NS::FVector3 CalculateNormal(uint32_t row, uint32_t column) const;

    private:
        /// @property @tooltip(Последний столбец совпадает с первым - нормали на стыке общие. Точки и UV обоих задаются отдельно)
        bool m_isClosed = false;

        uint32_t m_rows = 0;
        uint32_t m_columns = 0;
        SR_UTILS_NS::Vector<Point> m_points;

    };
}

#endif //SR_ENGINE_GRAPHICS_GRID_MESH_H
