//
// Created by Monika on 11.12.2026.
//

#include <Graphics/Types/Geometry/MeshCombiner.h>

#include <Utils/ECS/GameObject.h>
#include <Utils/Types/RawMesh.h>

#include <Codegen/MeshCombiner.generated.hpp>

namespace SR_GTYPES_NS {
    static const auto MeshCombinerLayout = SR_UTILS_NS::VertexLayoutDescription()
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Position, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::UV0, SR_UTILS_NS::VertexAttributeFormat::Float32, 2)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Normal, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Tangent, SR_UTILS_NS::VertexAttributeFormat::Float32, 4);

    void MeshCombiner::Update(float_t dt) {
        Super::Update(dt);

        if (!m_isBuildRequested || !IsSourcesLoaded()) {
            return;
        }

        auto&& pGameObject = GetGameObject();
        auto&& pMesh = pGameObject ? pGameObject->GetComponent<ProceduralMesh>() : nullptr;
        if (!pMesh) {
            SR_ERROR("MeshCombiner::Update() : the object has no ProceduralMesh!");
            m_isBuildRequested = false;
            return;
        }

        Combine(*pMesh);
        m_builtElements = m_elements;
        m_isBuildRequested = false;
    }

    void MeshCombiner::Clear() {
        m_elements.clear();
    }

    void MeshCombiner::AddMesh(int32_t model, int32_t meshId, const SR_MATH_NS::FVector3& position, const SR_MATH_NS::Quaternion& rotation) {
        if (model < 0 || static_cast<uint32_t>(model) >= m_sources.size()) {
            SR_ERROR("MeshCombiner::AddMesh() : unknown model {}!", model);
            return;
        }

        m_elements.emplace_back(Element {
            .source = static_cast<uint32_t>(model),
            .meshId = meshId,
            .position = position,
            .rotation = rotation
        });
    }

    void MeshCombiner::Build() {
        m_isBuildRequested = !IsSameElements();
    }

    bool MeshCombiner::IsSameElements() const {
        if (m_elements.size() != m_builtElements.size()) {
            return false;
        }

        for (uint32_t i = 0; i < m_elements.size(); ++i) {
            auto&& element = m_elements[i];
            auto&& built = m_builtElements[i];
            if (element.source != built.source || element.meshId != built.meshId
                || !element.position.IsEquals(built.position, SR_EPSILON) || !element.rotation.IsEquals(built.rotation, SR_EPSILON)
            ) {
                return false;
            }
        }
        return true;
    }

    int32_t MeshCombiner::GetModel(const SR_UTILS_NS::Path& path) {
        for (uint32_t i = 0; i < m_sources.size(); ++i) {
            if (m_sources[i].GetMeshPath() == path) {
                return static_cast<int32_t>(i);
            }
        }

        m_sources.emplace_back().SetRawMesh(path);
        return static_cast<int32_t>(m_sources.size()) - 1;
    }

    bool MeshCombiner::IsSourcesLoaded() const {
        for (auto&& source : m_sources) {
            if (source.GetRawMesh() && !source.GetRawMesh()->CanBeUsed()) {
                return false;
            }
        }
        return true;
    }

    void MeshCombiner::Combine(ProceduralMesh& mesh) const {
        SR_TRACY_ZONE;

        auto&& getRawMesh = [this](const Element& element) -> const SR_HTYPES_NS::RawMesh* {
            auto&& pRawMesh = m_sources[element.source].GetRawMesh();
            if (!pRawMesh || element.meshId < 0 || static_cast<uint32_t>(element.meshId) >= pRawMesh->GetMeshesCount()) {
                return nullptr;
            }
            return pRawMesh.Get();
        };

        uint64_t verticesCount = 0;
        uint64_t indicesCount = 0;
        for (auto&& element : m_elements) {
            auto&& pRawMesh = getRawMesh(element);
            if (!pRawMesh) {
                SR_ERROR("MeshCombiner::Combine() : mesh {} is not found in \"{}\"!", element.meshId, m_sources[element.source].GetMeshStringPath());
                continue;
            }
            verticesCount += pRawMesh->GetVertexBuffer(element.meshId, MeshCombinerLayout).GetVertexCount();
            indicesCount += pRawMesh->GetIndices(element.meshId).size();
        }

        SR_HTYPES_NS::FastMemoryArray<uint32_t> indices;
        if (verticesCount == 0 || indicesCount == 0) {
            mesh.SwapIndices(indices);
            return;
        }

        SR_UTILS_NS::VertexDataBuffer vertices;
        vertices.SetLayout(MeshCombinerLayout);
        vertices.Allocate(verticesCount);
        indices.resize(indicesCount);

        const uint64_t stride = MeshCombinerLayout.GetStride();
        const uint64_t positionOffset = MeshCombinerLayout.Find(SR_UTILS_NS::VertexAttribute::Position)->offset;
        const uint64_t normalOffset = MeshCombinerLayout.Find(SR_UTILS_NS::VertexAttribute::Normal)->offset;
        const uint64_t tangentOffset = MeshCombinerLayout.Find(SR_UTILS_NS::VertexAttribute::Tangent)->offset;

        float_t low[3] = { SR_FLOAT_MAX, SR_FLOAT_MAX, SR_FLOAT_MAX };
        float_t high[3] = { -SR_FLOAT_MAX, -SR_FLOAT_MAX, -SR_FLOAT_MAX };

        uint8_t* pVertex = vertices.data.data();
        uint32_t* pIndex = indices.data();
        uint32_t firstVertex = 0;

        for (auto&& element : m_elements) {
            auto&& pRawMesh = getRawMesh(element);
            if (!pRawMesh) {
                continue;
            }

            auto&& source = pRawMesh->GetVertexBuffer(element.meshId, MeshCombinerLayout);
            const uint64_t sourceCount = source.GetVertexCount();
            std::memcpy(pVertex, source.GetRawData(), sourceCount * stride);

            const SR_MATH_NS::FVector3 axisX = element.rotation * SR_MATH_NS::FVector3(1.f, 0.f, 0.f);
            const SR_MATH_NS::FVector3 axisY = element.rotation * SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
            const SR_MATH_NS::FVector3 axisZ = element.rotation * SR_MATH_NS::FVector3(0.f, 0.f, 1.f);
            const float_t rotation[9] = { axisX.x, axisY.x, axisZ.x, axisX.y, axisY.y, axisZ.y, axisX.z, axisY.z, axisZ.z };
            const float_t translation[3] = { element.position.x, element.position.y, element.position.z };

            /// Вершин десятки тысяч: только арифметика, без операторов Vector3 и Quaternion
            for (uint64_t i = 0; i < sourceCount; ++i, pVertex += stride) {
                for (const uint64_t offset : { positionOffset, normalOffset, tangentOffset }) {
                    auto&& pValue = reinterpret_cast<float_t*>(pVertex + offset);
                    const float_t x = pValue[0];
                    const float_t y = pValue[1];
                    const float_t z = pValue[2];
                    pValue[0] = rotation[0] * x + rotation[1] * y + rotation[2] * z;
                    pValue[1] = rotation[3] * x + rotation[4] * y + rotation[5] * z;
                    pValue[2] = rotation[6] * x + rotation[7] * y + rotation[8] * z;
                }

                auto&& pPosition = reinterpret_cast<float_t*>(pVertex + positionOffset);
                for (uint32_t axis = 0; axis < 3; ++axis) {
                    const float_t value = pPosition[axis] + translation[axis];
                    pPosition[axis] = value;
                    low[axis] = value < low[axis] ? value : low[axis];
                    high[axis] = value > high[axis] ? value : high[axis];
                }
            }

            for (const uint32_t index : pRawMesh->GetIndices(element.meshId)) {
                *pIndex++ = firstVertex + index;
            }
            firstVertex += static_cast<uint32_t>(sourceCount);
        }

        mesh.SetIndexedVertices(vertices);
        mesh.SwapIndices(indices);
        mesh.SetAABB(SR_MATH_NS::AABB(SR_MATH_NS::FVector3(low[0], low[1], low[2]), SR_MATH_NS::FVector3(high[0], high[1], high[2])));
    }
}
