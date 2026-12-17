//
// Created by Monika on 17.12.2026.
//

#include <Graphics/Types/Geometry/ConvexMesh.h>

#include <Utils/ECS/GameObject.h>

#include <Codegen/ConvexMesh.generated.hpp>

namespace SR_GTYPES_NS {
    /// Доля наибольшего полуразмера
    static constexpr float_t CONVEX_MESH_TOLERANCE = 0.0001f;

    static const auto ConvexMeshLayout = SR_UTILS_NS::VertexLayoutDescription()
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Position, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::UV0, SR_UTILS_NS::VertexAttributeFormat::Float32, 2)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Normal, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Tangent, SR_UTILS_NS::VertexAttributeFormat::Float32, 4);

    void ConvexMesh::GetFaceAxes(const SR_MATH_NS::FVector3& normal, SR_MATH_NS::FVector3& axisU, SR_MATH_NS::FVector3& axisV) {
        const SR_MATH_NS::FVector3 helper = SR_ABS(normal.y) < 0.9f ? SR_MATH_NS::FVector3(0.f, 1.f, 0.f) : SR_MATH_NS::FVector3(1.f, 0.f, 0.f);
        axisU = helper.Cross(normal).Normalized();
        axisV = normal.Cross(axisU);
    }

    void ConvexMesh::SetBox(const SR_MATH_NS::FVector3& halfSize, int32_t surface) {
        m_faces.clear();
        m_tolerance = SR_MAX(SR_MAX(halfSize.x, halfSize.y), halfSize.z) * CONVEX_MESH_TOLERANCE;

        if (halfSize.x <= 0.f || halfSize.y <= 0.f || halfSize.z <= 0.f) {
            SR_ERROR("ConvexMesh::SetBox() : the size must be positive!");
            return;
        }

        const float_t sizes[3] = { halfSize.x, halfSize.y, halfSize.z };
        for (int32_t i = 0; i < 6; ++i) {
            const int32_t axis = i / 2;
            const float_t side = i % 2 == 0 ? 1.f : -1.f;

            auto&& face = m_faces.emplace_back();
            face.normal = SR_MATH_NS::FVector3(axis == 0 ? side : 0.f, axis == 1 ? side : 0.f, axis == 2 ? side : 0.f);
            face.distance = sizes[axis];
            face.surface = surface;

            SR_MATH_NS::FVector3 axisU;
            SR_MATH_NS::FVector3 axisV;
            GetFaceAxes(face.normal, axisU, axisV);

            const SR_MATH_NS::FVector3 center = face.normal * face.distance;
            const SR_MATH_NS::FVector3 sideU = axisU * SR_ABS(axisU.Dot(halfSize));
            const SR_MATH_NS::FVector3 sideV = axisV * SR_ABS(axisV.Dot(halfSize));
            face.points.emplace_back(center - sideU - sideV);
            face.points.emplace_back(center + sideU - sideV);
            face.points.emplace_back(center + sideU + sideV);
            face.points.emplace_back(center - sideU + sideV);
        }
    }

    void ConvexMesh::AddPoint(SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& points, const SR_MATH_NS::FVector3& point) const {
        for (auto&& existing : points) {
            if ((existing - point).LengthSq() <= m_tolerance * m_tolerance) {
                return;
            }
        }
        points.emplace_back(point);
    }

    void ConvexMesh::ClipFace(const Face& face, const SR_MATH_NS::FVector3& normal, float_t distance, Face& result,
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& border
    ) const {
        result.normal = face.normal;
        result.distance = face.distance;
        result.surface = face.surface;

        const uint32_t count = static_cast<uint32_t>(face.points.size());
        for (uint32_t i = 0; i < count; ++i) {
            const SR_MATH_NS::FVector3& current = face.points[i];
            const SR_MATH_NS::FVector3& next = face.points[(i + 1) % count];
            const float_t currentHeight = current.Dot(normal) - distance;
            const float_t nextHeight = next.Dot(normal) - distance;

            if (currentHeight <= m_tolerance) {
                AddPoint(result.points, current);
                if (currentHeight >= -m_tolerance) {
                    AddPoint(border, current);
                }
            }

            const bool isCrossed = (currentHeight > m_tolerance && nextHeight < -m_tolerance) || (currentHeight < -m_tolerance && nextHeight > m_tolerance);
            if (isCrossed) {
                const SR_MATH_NS::FVector3 point = current + (next - current) * (currentHeight / (currentHeight - nextHeight));
                AddPoint(result.points, point);
                AddPoint(border, point);
            }
        }
    }

    bool ConvexMesh::Cut(const SR_MATH_NS::FVector3& normal, float_t distance, int32_t surface) {
        SR_TRACY_ZONE;

        const float_t length = normal.Length();
        if (m_faces.empty() || length <= 0.f) {
            return false;
        }

        const SR_MATH_NS::FVector3 direction = normal / length;

        bool hasOutside = false;
        bool hasInside = false;
        for (auto&& face : m_faces) {
            for (auto&& point : face.points) {
                const float_t height = point.Dot(direction) - distance;
                hasOutside = hasOutside || height > m_tolerance;
                hasInside = hasInside || height < -m_tolerance;
            }
        }

        if (!hasOutside || !hasInside) {
            return false;
        }

        SR_UTILS_NS::Vector<Face> faces;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> border;
        faces.reserve(m_faces.size() + 1);

        for (auto&& face : m_faces) {
            Face clipped;
            ClipFace(face, direction, distance, clipped, border);
            if (clipped.points.size() >= 3) {
                faces.emplace_back(std::move(clipped));
            }
        }

        if (border.size() < 3) {
            return false;
        }

        SR_MATH_NS::FVector3 center;
        for (auto&& point : border) {
            center += point;
        }
        center /= static_cast<float_t>(border.size());

        SR_MATH_NS::FVector3 axisU;
        SR_MATH_NS::FVector3 axisV;
        GetFaceAxes(direction, axisU, axisV);

        auto&& getAngle = [&](const SR_MATH_NS::FVector3& point) {
            const SR_MATH_NS::FVector3 offset = point - center;
            return std::atan2(offset.Dot(axisV), offset.Dot(axisU));
        };

        std::sort(border.begin(), border.end(), [&](const SR_MATH_NS::FVector3& left, const SR_MATH_NS::FVector3& right) {
            return getAngle(left) < getAngle(right);
        });

        auto&& cap = faces.emplace_back();
        cap.normal = direction;
        cap.distance = distance;
        cap.surface = surface;
        cap.points = std::move(border);

        m_faces = std::move(faces);
        return true;
    }

    void ConvexMesh::Save() {
        m_savedFaces = m_faces;
        m_savedTolerance = m_tolerance;
    }

    void ConvexMesh::Restore() {
        m_faces = m_savedFaces;
        m_tolerance = m_savedTolerance;
    }

    void ConvexMesh::Build() {
        SR_TRACY_ZONE;

        auto&& pGameObject = GetGameObject();
        auto&& pMesh = pGameObject ? pGameObject->GetComponent<ProceduralMesh>() : nullptr;
        if (!pMesh) {
            SR_ERROR("ConvexMesh::Build() : the object has no ProceduralMesh!");
            return;
        }

        /// Грань - веер вокруг середины
        uint32_t verticesCount = 0;
        uint32_t indicesCount = 0;
        for (auto&& face : m_faces) {
            verticesCount += static_cast<uint32_t>(face.points.size()) + 1;
            indicesCount += static_cast<uint32_t>(face.points.size()) * 3;
        }

        SR_HTYPES_NS::FastMemoryArray<uint32_t> indices;
        if (indicesCount == 0) {
            pMesh->SwapIndices(indices);
            return;
        }

        SR_UTILS_NS::VertexDataBuffer vertices;
        vertices.SetLayout(ConvexMeshLayout);
        vertices.Allocate(verticesCount);
        indices.resize(indicesCount);

        const uint64_t stride = ConvexMeshLayout.GetStride();
        const uint64_t positionOffset = ConvexMeshLayout.Find(SR_UTILS_NS::VertexAttribute::Position)->offset;
        const uint64_t uvOffset = ConvexMeshLayout.Find(SR_UTILS_NS::VertexAttribute::UV0)->offset;
        const uint64_t normalOffset = ConvexMeshLayout.Find(SR_UTILS_NS::VertexAttribute::Normal)->offset;
        const uint64_t tangentOffset = ConvexMeshLayout.Find(SR_UTILS_NS::VertexAttribute::Tangent)->offset;

        const float_t stripsCount = static_cast<float_t>(SR_MAX(m_surfacesCount, 1u));

        SR_MATH_NS::FVector3 low = m_faces.front().points.front();
        SR_MATH_NS::FVector3 high = low;

        uint8_t* pVertex = vertices.data.data();
        uint32_t* pIndex = indices.data();
        uint32_t firstVertex = 0;

        for (auto&& face : m_faces) {
            SR_MATH_NS::FVector3 axisU;
            SR_MATH_NS::FVector3 axisV;
            GetFaceAxes(face.normal, axisU, axisV);

            SR_MATH_NS::FVector3 center;
            for (auto&& point : face.points) {
                center += point;
            }
            center /= static_cast<float_t>(face.points.size());

            auto&& addVertex = [&](const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& normal) {
                float_t u = 0.5f + position.Dot(axisU) * m_uvScale;
                const float_t v = 0.5f + position.Dot(axisV) * m_uvScale;
                if (stripsCount > 1.f) {
                    /// Соседняя полоса не должна попасть в выборку мипов у края
                    u = (static_cast<float_t>(face.surface) + SR_CLAMP(u, 0.03f, 0.97f)) / stripsCount;
                }

                auto&& pPosition = reinterpret_cast<float_t*>(pVertex + positionOffset);
                pPosition[0] = position.x;
                pPosition[1] = position.y;
                pPosition[2] = position.z;

                auto&& pUV = reinterpret_cast<float_t*>(pVertex + uvOffset);
                pUV[0] = u;
                pUV[1] = v;

                auto&& pNormal = reinterpret_cast<float_t*>(pVertex + normalOffset);
                pNormal[0] = normal.x;
                pNormal[1] = normal.y;
                pNormal[2] = normal.z;

                auto&& pTangent = reinterpret_cast<float_t*>(pVertex + tangentOffset);
                pTangent[0] = axisU.x;
                pTangent[1] = axisU.y;
                pTangent[2] = axisU.z;
                pTangent[3] = 1.f;

                pVertex += stride;
            };

            addVertex(center, face.normal);
            for (auto&& point : face.points) {
                const SR_MATH_NS::FVector3 inward = (center - point).Normalized();
                addVertex(point, (face.normal + inward * m_concavity).Normalized());
                low = low.Min(point);
                high = high.Max(point);
            }

            const uint32_t count = static_cast<uint32_t>(face.points.size());
            for (uint32_t i = 0; i < count; ++i) {
                *pIndex++ = firstVertex;
                *pIndex++ = firstVertex + 1 + i;
                *pIndex++ = firstVertex + 1 + (i + 1) % count;
            }
            firstVertex += count + 1;
        }

        pMesh->SetIndexedVertices(vertices);
        pMesh->SwapIndices(indices);
        pMesh->SetAABB(SR_MATH_NS::AABB(low, high));
    }

    const ConvexMesh::Face* ConvexMesh::FindFace(int32_t face) const {
        if (face < 0 || static_cast<uint32_t>(face) >= m_faces.size()) {
            SR_ERROR("ConvexMesh::FindFace() : no face {}!", face);
            return nullptr;
        }
        return &m_faces[face];
    }

    bool ConvexMesh::IsValidEdge(int32_t face, int32_t edge) const {
        auto&& pFace = FindFace(face);
        if (!pFace) {
            return false;
        }

        if (edge < 0 || static_cast<uint32_t>(edge) >= pFace->points.size()) {
            SR_ERROR("ConvexMesh::IsValidEdge() : face {} has no edge {}!", face, edge);
            return false;
        }
        return true;
    }

    int32_t ConvexMesh::GetFacesCount() const {
        return static_cast<int32_t>(m_faces.size());
    }

    SR_MATH_NS::FVector3 ConvexMesh::GetFaceNormal(int32_t face) const {
        auto&& pFace = FindFace(face);
        return pFace ? pFace->normal : SR_MATH_NS::FVector3();
    }

    float_t ConvexMesh::GetFaceDistance(int32_t face) const {
        auto&& pFace = FindFace(face);
        return pFace ? pFace->distance : 0.f;
    }

    int32_t ConvexMesh::GetFaceSurface(int32_t face) const {
        auto&& pFace = FindFace(face);
        return pFace ? pFace->surface : 0;
    }

    int32_t ConvexMesh::Raycast(const SR_MATH_NS::FVector3& origin, const SR_MATH_NS::FVector3& direction) const {
        int32_t result = SR_ID_INVALID;
        float_t enter = -SR_FLOAT_MAX;
        float_t leave = SR_FLOAT_MAX;

        for (uint32_t i = 0; i < m_faces.size(); ++i) {
            const float_t slope = m_faces[i].normal.Dot(direction);
            const float_t height = m_faces[i].normal.Dot(origin) - m_faces[i].distance;

            if (SR_ABS(slope) < static_cast<float_t>(SR_EPSILON)) {
                if (height > 0.f) {
                    return SR_ID_INVALID;
                }
                continue;
            }

            const float_t time = -height / slope;
            if (slope > 0.f) {
                leave = SR_MIN(leave, time);
            }
            else if (time > enter) {
                enter = time;
                result = static_cast<int32_t>(i);
            }
        }

        return enter >= 0.f && enter <= leave ? result : SR_ID_INVALID;
    }

    int32_t ConvexMesh::GetEdgesCount(int32_t face) const {
        auto&& pFace = FindFace(face);
        return pFace ? static_cast<int32_t>(pFace->points.size()) : 0;
    }

    int32_t ConvexMesh::FindNearestEdge(int32_t face, const SR_MATH_NS::FVector3& point) const {
        auto&& pFace = FindFace(face);
        if (!pFace) {
            return SR_ID_INVALID;
        }

        int32_t result = SR_ID_INVALID;
        float_t nearest = SR_FLOAT_MAX;
        const uint32_t count = static_cast<uint32_t>(pFace->points.size());
        for (uint32_t i = 0; i < count; ++i) {
            const SR_MATH_NS::FVector3& start = pFace->points[i];
            const SR_MATH_NS::FVector3 edge = pFace->points[(i + 1) % count] - start;
            const float_t share = SR_CLAMP((point - start).Dot(edge) / edge.LengthSq(), 0.f, 1.f);
            const float_t distance = (start + edge * share - point).LengthSq();
            if (distance < nearest) {
                nearest = distance;
                result = static_cast<int32_t>(i);
            }
        }
        return result;
    }

    SR_MATH_NS::FVector3 ConvexMesh::GetEdgeStart(int32_t face, int32_t edge) const {
        return IsValidEdge(face, edge) ? m_faces[face].points[edge] : SR_MATH_NS::FVector3();
    }

    SR_MATH_NS::FVector3 ConvexMesh::GetEdgeEnd(int32_t face, int32_t edge) const {
        return IsValidEdge(face, edge) ? m_faces[face].points[(edge + 1) % m_faces[face].points.size()] : SR_MATH_NS::FVector3();
    }

    int32_t ConvexMesh::GetNeighbour(int32_t face, int32_t edge) const {
        if (!IsValidEdge(face, edge)) {
            return SR_ID_INVALID;
        }

        const SR_MATH_NS::FVector3 middle = (GetEdgeStart(face, edge) + GetEdgeEnd(face, edge)) * 0.5f;

        /// Точки соседних граней совпадают только с точностью m_tolerance, поэтому сосед - по ближайшей плоскости
        int32_t result = SR_ID_INVALID;
        float_t nearest = SR_FLOAT_MAX;
        for (uint32_t i = 0; i < m_faces.size(); ++i) {
            const float_t distance = SR_ABS(m_faces[i].normal.Dot(middle) - m_faces[i].distance);
            if (static_cast<int32_t>(i) != face && distance < nearest) {
                nearest = distance;
                result = static_cast<int32_t>(i);
            }
        }
        return result;
    }

    float_t ConvexMesh::GetVolume() const {
        float_t volume = 0.f;
        for (auto&& face : m_faces) {
            for (uint32_t i = 1; i + 1 < face.points.size(); ++i) {
                volume += face.points[0].Dot(face.points[i].Cross(face.points[i + 1]));
            }
        }
        return volume / 6.f;
    }

    SR_MATH_NS::FVector3 ConvexMesh::GetCenter() const {
        SR_MATH_NS::FVector3 center;
        float_t volume = 0.f;
        for (auto&& face : m_faces) {
            for (uint32_t i = 1; i + 1 < face.points.size(); ++i) {
                const float_t part = face.points[0].Dot(face.points[i].Cross(face.points[i + 1]));
                center += (face.points[0] + face.points[i] + face.points[i + 1]) * (part * 0.25f);
                volume += part;
            }
        }
        return volume > 0.f ? center / volume : SR_MATH_NS::FVector3();
    }

    float_t ConvexMesh::GetExtent(const SR_MATH_NS::FVector3& direction) const {
        float_t low = SR_FLOAT_MAX;
        float_t high = -SR_FLOAT_MAX;
        for (auto&& face : m_faces) {
            for (auto&& point : face.points) {
                const float_t height = point.Dot(direction);
                low = SR_MIN(low, height);
                high = SR_MAX(high, height);
            }
        }
        return m_faces.empty() ? 0.f : high - low;
    }
}
