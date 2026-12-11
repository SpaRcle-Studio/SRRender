//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_MESH_COMBINER_H
#define SR_ENGINE_GRAPHICS_MESH_COMBINER_H

#include <Graphics/Types/Geometry/ProceduralMesh.h>

#include <Utils/ECS/Component.h>
#include <Utils/Types/IRawMeshHolder.h>

namespace SR_GTYPES_NS {
    /// Собирает меши из файлов моделей в один ProceduralMesh того же объекта: весь набор рисуется одним вызовом.
    /// Набор задаётся целиком: Clear, AddMesh для каждого меша (модели - номерами GetModel), Build. Модели загружаются асинхронно: пока готовы не
    /// все, виден прежний меш.
    /// @category(Render)
    class SR_GRAPHICS_DLL_API MeshCombiner final : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;

        struct Element {
            uint32_t source = 0;
            int32_t meshId = 0;
            SR_MATH_NS::FVector3 position;
            SR_MATH_NS::Quaternion rotation;
        };

    public:
        void Update(float_t dt) override;

        /// @method
        void Clear();
        /// Номер файла модели для AddMesh, не меняется до уничтожения компонента
        /// @method
        SR_NODISCARD int32_t GetModel(const SR_UTILS_NS::Path& path);
        /// Положение и поворот - в осях объекта
        /// @method
        void AddMesh(int32_t model, int32_t meshId, const SR_MATH_NS::FVector3& position, const SR_MATH_NS::Quaternion& rotation);
        /// Тот же набор, что в прошлый раз, заново не собирается
        /// @method
        void Build();

        /// Меш последнего Build уже собран
        /// @method @evaluate
        SR_NODISCARD bool IsBuilt() const noexcept { return !m_isBuildRequested; }

    private:
        SR_NODISCARD bool IsSourcesLoaded() const;
        SR_NODISCARD bool IsSameElements() const;

        void Combine(ProceduralMesh& mesh) const;

    private:
        /// Модели всех прошлых наборов: пересборка не выгружает и не загружает их заново
        SR_UTILS_NS::Vector<SR_HTYPES_NS::IRawMeshHolder> m_sources;
        SR_UTILS_NS::Vector<Element> m_elements;
        /// набор, из которого собран нынешний меш
        SR_UTILS_NS::Vector<Element> m_builtElements;
        bool m_isBuildRequested = false;

    };
}

#endif //SR_ENGINE_GRAPHICS_MESH_COMBINER_H
