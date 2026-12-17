//
// Created by Monika on 17.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_CONVEX_MESH_H
#define SR_ENGINE_GRAPHICS_CONVEX_MESH_H

#include <Graphics/Types/Geometry/ProceduralMesh.h>

#include <Utils/ECS/Component.h>

namespace SR_GTYPES_NS {
    /// Выпуклый многогранник, от которого плоскостями отсекаются части. Рисует его ProceduralMesh того же объекта.
    /// Форма меняется сразу, меш - только по Build. Все точки и направления - в осях объекта, номера граней и рёбер
    /// действительны до следующего изменения формы.
    /// @category(Render)
    class SR_GRAPHICS_DLL_API ConvexMesh final : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;

        struct Face {
            SR_MATH_NS::FVector3 normal;
            float_t distance = 0.f;
            int32_t surface = 0;
            /// Обход, при котором Cross соседних рёбер направлен вдоль normal
            SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> points;
        };

    public:
        /// Прежняя форма заменяется коробкой с центром в начале координат
        /// @method
        void SetBox(const SR_MATH_NS::FVector3& halfSize, int32_t surface);

        /// Отсекает всё, что дальше distance вдоль normal. false - плоскость прошла мимо или не оставила бы ничего,
        /// форма не изменилась
        /// @method
        bool Cut(const SR_MATH_NS::FVector3& normal, float_t distance, int32_t surface);

        /// Запоминает форму для Restore: пробные Cut без Build не видны
        /// @method
        void Save();
        /// Возвращает форму последнего Save
        /// @method
        void Restore();

        /// @method
        void Build();

        /// @method @evaluate
        SR_NODISCARD int32_t GetFacesCount() const;
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetFaceNormal(int32_t face) const;
        /// @method @evaluate
        SR_NODISCARD float_t GetFaceDistance(int32_t face) const;
        /// @method @evaluate
        SR_NODISCARD int32_t GetFaceSurface(int32_t face) const;

        /// Грань, в которую луч входит снаружи, -1 - мимо
        /// @method @evaluate
        SR_NODISCARD int32_t Raycast(const SR_MATH_NS::FVector3& origin, const SR_MATH_NS::FVector3& direction) const;

        /// @method @evaluate
        SR_NODISCARD int32_t GetEdgesCount(int32_t face) const;
        /// Ребро грани, ближайшее к точке, -1 - нет такой грани
        /// @method @evaluate
        SR_NODISCARD int32_t FindNearestEdge(int32_t face, const SR_MATH_NS::FVector3& point) const;
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetEdgeStart(int32_t face, int32_t edge) const;
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetEdgeEnd(int32_t face, int32_t edge) const;
        /// Грань по другую сторону ребра, -1 - нет такого ребра
        /// @method @evaluate
        SR_NODISCARD int32_t GetNeighbour(int32_t face, int32_t edge) const;

        /// @method @evaluate
        SR_NODISCARD float_t GetVolume() const;
        /// Центр объема
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetCenter() const;
        /// Размер вдоль единичного направления
        /// @method @evaluate
        SR_NODISCARD float_t GetExtent(const SR_MATH_NS::FVector3& direction) const;

    private:
        SR_NODISCARD const Face* FindFace(int32_t face) const;
        SR_NODISCARD bool IsValidEdge(int32_t face, int32_t edge) const;

        /// Точки грани ближе distance вдоль normal; точки на самой плоскости добавляются и в border
        void ClipFace(const Face& face, const SR_MATH_NS::FVector3& normal, float_t distance, Face& result, SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& border) const;
        void AddPoint(SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& points, const SR_MATH_NS::FVector3& point) const;

        static void GetFaceAxes(const SR_MATH_NS::FVector3& normal, SR_MATH_NS::FVector3& axisU, SR_MATH_NS::FVector3& axisV);

    private:
        /// @property @tooltip(Сколько поверхностей лежит в текстуре полосами слева направо - номер полосы задаёт surface грани)
        uint32_t m_surfacesCount = 1;

        /// @property @drag(0.1f) @tooltip(Повторов текстуры на единицу длины)
        float_t m_uvScale = 1.f;

        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Наклон нормалей у краёв к середине грани - плоская грань освещается как вогнутая)
        float_t m_concavity = 0.f;

        SR_UTILS_NS::Vector<Face> m_faces;
        SR_UTILS_NS::Vector<Face> m_savedFaces;
        /// Точки ближе друг к другу считаются одной
        float_t m_tolerance = 0.f;
        float_t m_savedTolerance = 0.f;

    };
}

#endif //SR_ENGINE_GRAPHICS_CONVEX_MESH_H
