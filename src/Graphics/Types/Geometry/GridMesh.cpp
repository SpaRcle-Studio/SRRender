//
// Created by Monika on 17.12.2026.
//

#include <Graphics/Types/Geometry/GridMesh.h>

#include <Utils/ECS/GameObject.h>

#include <Codegen/GridMesh.generated.hpp>

namespace SR_GTYPES_NS {
    /// Точки ближе друг к другу считаются совпадающими
    static constexpr float_t GRID_MESH_TOLERANCE = 0.00001f;

    static const auto GridMeshLayout = SR_UTILS_NS::VertexLayoutDescription()
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Position, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::UV0, SR_UTILS_NS::VertexAttributeFormat::Float32, 2)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Normal, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Tangent, SR_UTILS_NS::VertexAttributeFormat::Float32, 4);

    void GridMesh::SetSize(int32_t rows, int32_t columns) {
        m_points.clear();
        m_rows = static_cast<uint32_t>(SR_MAX(rows, 0));
        m_columns = static_cast<uint32_t>(SR_MAX(columns, 0));
        m_points.resize(static_cast<uint64_t>(m_rows) * m_columns);
    }

    bool GridMesh::IsValidRows(int32_t row, int32_t count) const {
        if (row < 0 || count < 0 || static_cast<uint64_t>(row) + count > m_rows) {
            SR_ERROR("GridMesh::IsValidRows() : no rows {} + {}, there are {}!", row, count, m_rows);
            return false;
        }
        return true;
    }

    void GridMesh::InsertRows(int32_t row, int32_t count) {
        if (count <= 0 || !IsValidRows(row, 1)) {
            return;
        }

        const uint64_t start = static_cast<uint64_t>(row) * m_columns;
        const uint64_t added = static_cast<uint64_t>(count) * m_columns;
        const uint64_t before = m_points.size();
        m_points.resize(before + added);

        for (uint64_t i = before; i > start; --i) {
            m_points[i - 1 + added] = m_points[i - 1];
        }
        for (uint64_t i = 0; i < added; ++i) {
            m_points[start + i] = m_points[start + added + i % m_columns];
        }
        m_rows += static_cast<uint32_t>(count);
    }

    void GridMesh::RemoveRows(int32_t row, int32_t count) {
        if (count <= 0 || !IsValidRows(row, count)) {
            return;
        }

        const uint64_t removed = static_cast<uint64_t>(count) * m_columns;
        for (uint64_t i = static_cast<uint64_t>(row) * m_columns; i + removed < m_points.size(); ++i) {
            m_points[i] = m_points[i + removed];
        }
        m_points.resize(m_points.size() - removed);
        m_rows -= static_cast<uint32_t>(count);
    }

    int32_t GridMesh::GetRowsCount() const {
        return static_cast<int32_t>(m_rows);
    }

    int32_t GridMesh::GetColumnsCount() const {
        return static_cast<int32_t>(m_columns);
    }

    void GridMesh::SetPoint(int32_t row, int32_t column, const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector2& uv) {
        if (row < 0 || column < 0 || static_cast<uint32_t>(row) >= m_rows || static_cast<uint32_t>(column) >= m_columns) {
            SR_ERROR("GridMesh::SetPoint() : no point {}, {}!", row, column);
            return;
        }

        auto&& point = m_points[static_cast<uint64_t>(row) * m_columns + column];
        point.position = position;
        point.uv = uv;
    }

    SR_MATH_NS::FVector3 GridMesh::GetPoint(int32_t row, int32_t column) const {
        if (row < 0 || column < 0 || static_cast<uint32_t>(row) >= m_rows || static_cast<uint32_t>(column) >= m_columns) {
            SR_ERROR("GridMesh::GetPoint() : no point {}, {}!", row, column);
            return SR_MATH_NS::FVector3();
        }
        return m_points[static_cast<uint64_t>(row) * m_columns + column].position;
    }

    SR_MATH_NS::FVector3 GridMesh::CalculateNormal(uint32_t row, uint32_t column) const {
        const Point* pPoints = m_points.data();
        const uint32_t columns = m_columns;
        const SR_MATH_NS::FVector3& position = pPoints[static_cast<uint64_t>(row) * columns + column].position;

        auto&& isSame = [&](const SR_MATH_NS::FVector3& other) {
            return (other - position).LengthSq() < GRID_MESH_TOLERANCE * GRID_MESH_TOLERANCE;
        };

        /// Ближайшие отличающиеся точки столбца. Сосед совпал - это ребро, и его другая сторона на нормаль не влияет
        const bool isLowSame = row > 0 && isSame(pPoints[static_cast<uint64_t>(row - 1) * columns + column].position);
        const bool isHighSame = row + 1 < m_rows && isSame(pPoints[static_cast<uint64_t>(row + 1) * columns + column].position);
        uint32_t low = row;
        uint32_t high = row;
        if (!isLowSame || isHighSame) {
            while (low > 0 && isSame(pPoints[static_cast<uint64_t>(low) * columns + column].position)) {
                --low;
            }
        }
        if (!isHighSame || isLowSame) {
            while (high + 1 < m_rows && isSame(pPoints[static_cast<uint64_t>(high) * columns + column].position)) {
                ++high;
            }
        }

        const uint32_t last = columns - 1;
        const uint32_t left = column > 0 ? column - 1 : (m_isClosed ? last - 1 : 0);
        const uint32_t right = column < last ? column + 1 : (m_isClosed ? 1 : last);

        const SR_MATH_NS::FVector3 along = pPoints[static_cast<uint64_t>(high) * columns + column].position - pPoints[static_cast<uint64_t>(low) * columns + column].position;
        /// В точке, где столбцы сходятся, направление поперёк берётся с соседней строки
        uint32_t side = row;
        SR_MATH_NS::FVector3 across = pPoints[static_cast<uint64_t>(side) * columns + right].position - pPoints[static_cast<uint64_t>(side) * columns + left].position;
        if (across.LengthSq() < GRID_MESH_TOLERANCE * GRID_MESH_TOLERANCE) {
            side = high != row ? high : low;
            across = pPoints[static_cast<uint64_t>(side) * columns + right].position - pPoints[static_cast<uint64_t>(side) * columns + left].position;
        }

        const SR_MATH_NS::FVector3 normal = along.Cross(across);
        const float_t length = normal.Length();
        return length > 0.f ? normal / length : SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
    }

    void GridMesh::Build() {
        SR_TRACY_ZONE;

        auto&& pGameObject = GetGameObject();
        auto&& pMesh = pGameObject ? pGameObject->GetComponent<ProceduralMesh>() : nullptr;
        if (!pMesh) {
            SR_ERROR("GridMesh::Build() : the object has no ProceduralMesh!");
            return;
        }

        SR_HTYPES_NS::FastMemoryArray<uint32_t> indices;
        if (m_rows < 2 || m_columns < (m_isClosed ? 4u : 2u)) {
            pMesh->SwapIndices(indices);
            return;
        }

        SR_UTILS_NS::VertexDataBuffer vertices;
        vertices.SetLayout(GridMeshLayout);
        vertices.Allocate(m_rows * m_columns);

        const uint64_t stride = GridMeshLayout.GetStride();
        const uint64_t positionOffset = GridMeshLayout.Find(SR_UTILS_NS::VertexAttribute::Position)->offset;
        const uint64_t uvOffset = GridMeshLayout.Find(SR_UTILS_NS::VertexAttribute::UV0)->offset;
        const uint64_t normalOffset = GridMeshLayout.Find(SR_UTILS_NS::VertexAttribute::Normal)->offset;
        const uint64_t tangentOffset = GridMeshLayout.Find(SR_UTILS_NS::VertexAttribute::Tangent)->offset;

        SR_MATH_NS::FVector3 lowest = m_points.front().position;
        SR_MATH_NS::FVector3 highest = lowest;

        uint8_t* pVertex = vertices.data.data();
        const Point* pPoint = m_points.data();
        for (uint32_t row = 0; row < m_rows; ++row) {
            const Point* pRow = pPoint;
            for (uint32_t column = 0; column < m_columns; ++column) {
                const SR_MATH_NS::FVector3 normal = CalculateNormal(row, column);

                const SR_MATH_NS::FVector3& left = pRow[column > 0 ? column - 1 : column].position;
                const SR_MATH_NS::FVector3& right = pRow[column + 1 < m_columns ? column + 1 : column].position;
                const SR_MATH_NS::FVector3 across = right - left;
                const float_t length = across.Length();
                const SR_MATH_NS::FVector3 tangent = length > 0.f ? across / length : SR_MATH_NS::FVector3(1.f, 0.f, 0.f);

                auto&& pPosition = reinterpret_cast<float_t*>(pVertex + positionOffset);
                pPosition[0] = pPoint->position.x;
                pPosition[1] = pPoint->position.y;
                pPosition[2] = pPoint->position.z;

                auto&& pUV = reinterpret_cast<float_t*>(pVertex + uvOffset);
                pUV[0] = pPoint->uv.x;
                pUV[1] = pPoint->uv.y;

                auto&& pNormal = reinterpret_cast<float_t*>(pVertex + normalOffset);
                pNormal[0] = normal.x;
                pNormal[1] = normal.y;
                pNormal[2] = normal.z;

                auto&& pTangent = reinterpret_cast<float_t*>(pVertex + tangentOffset);
                pTangent[0] = tangent.x;
                pTangent[1] = tangent.y;
                pTangent[2] = tangent.z;
                pTangent[3] = 1.f;

                lowest = lowest.Min(pPoint->position);
                highest = highest.Max(pPoint->position);
                pVertex += stride;
                ++pPoint;
            }
        }

        indices.resize(static_cast<uint64_t>(m_rows - 1) * (m_columns - 1) * 6);
        uint32_t* pIndex = indices.data();
        for (uint32_t row = 0; row + 1 < m_rows; ++row) {
            for (uint32_t column = 0; column + 1 < m_columns; ++column) {
                const uint32_t current = row * m_columns + column;
                const uint32_t next = current + m_columns;
                *pIndex++ = current;
                *pIndex++ = next;
                *pIndex++ = next + 1;
                *pIndex++ = current;
                *pIndex++ = next + 1;
                *pIndex++ = current + 1;
            }
        }

        pMesh->SetIndexedVertices(vertices);
        pMesh->SwapIndices(indices);
        pMesh->SetAABB(SR_MATH_NS::AABB(lowest, highest));
    }
}
