//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_PROPERTY_BINDING_H
#define SR_ENGINE_GRAPHICS_ANIMATION_PROPERTY_BINDING_H

#include <Graphics/Animations/AnimationCurve.h>

#include <Utils/ECS/Component.h>
#include <Utils/ECS/SceneObject.h>

namespace SR_ANIMATIONS_NS {
    class AnimationPose;

    /// Найденное свойство сегмента пути для меты владельца; другая мета - поиск заново
    struct AnimationPropertySegmentCache {
        const SR_UTILS_NS::SRClassMeta* pMeta = nullptr;
        const SR_UTILS_NS::Reflection::Property* pProperty = nullptr;
    };

    /// Кривая reflected-свойства объекта: число, bool, целое или поле вектора, цвета, кватерниона
    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationPropertyCurve : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// @property @tooltip(Путь объекта от объекта Animator через /, пусто - сам объект)
        SR_UTILS_NS::StringAtom path;
        /// @property @tooltip(Тип компонента объекта; пусто - сам объект, Transform - его трансформ)
        SR_UTILS_NS::StringAtom component;
        /// @property @tooltip(Путь свойства через точку: свойство, вложенные объекты, поле значения - x, y, z, w у векторов и кватерниона, r, g, b, a у цвета)
        SR_UTILS_NS::StringAtom property;
        /// @property
        AnimationCurve curve;
    };

    /// Чтение и запись числового значения по пути свойства через рефлексию. Свойство записывается через свой сеттер,
    /// затем вызывается его @onChanged и @onChanged владеющих свойств. Запись значения, совпадающего с текущим, пропускается
    class SR_GRAPHICS_DLL_API AnimationPropertyAccess final {
    public:
        AnimationPropertyAccess() = delete;

    public:
        static void SplitPath(SR_UTILS_NS::StringAtom path, char separator, SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom>& segments);
        /// Объект по пути от pRoot, затем его компонент (пусто - сам объект, Transform - его трансформ); nullptr - не найден
        SR_NODISCARD static SR_UTILS_NS::SRClass* FindOwner(SR_UTILS_NS::SceneObject* pRoot, std::span<const SR_UTILS_NS::StringAtom> objectPath, SR_UTILS_NS::StringAtom component);
        SR_NODISCARD static SR_UTILS_NS::SceneObject* FindObject(SR_UTILS_NS::SceneObject* pRoot, std::span<const SR_UTILS_NS::StringAtom> objectPath);
        /// Компонент объекта: пусто - сам объект, Transform - его трансформ; nullptr - не найден
        SR_NODISCARD static SR_UTILS_NS::SRClass* GetOwner(SR_UTILS_NS::SceneObject* pObject, SR_UTILS_NS::StringAtom component);
        SR_NODISCARD static bool IsTransform(SR_UTILS_NS::StringAtom component);

        /// cache - по элементу на сегмент path или пустой
        SR_NODISCARD static bool Read(SR_UTILS_NS::SRClass& owner, std::span<const SR_UTILS_NS::StringAtom> path, float_t& value,
            std::span<AnimationPropertySegmentCache> cache = { });
        /// bool записывается как value >= 0.5, целые округляются
        SR_NODISCARD static bool Write(SR_UTILS_NS::SRClass& owner, std::span<const SR_UTILS_NS::StringAtom> path, float_t value,
            std::span<AnimationPropertySegmentCache> cache = { });

    private:
        /// По имени поля или имени сериализации
        SR_NODISCARD static const SR_UTILS_NS::Reflection::Property* FindProperty(const SR_UTILS_NS::SRClassMeta* pMeta, SR_UTILS_NS::StringAtom name);
        SR_NODISCARD static bool Access(SR_UTILS_NS::SRClass& owner, std::span<const SR_UTILS_NS::StringAtom> path, std::span<AnimationPropertySegmentCache> cache,
            float_t* pRead, float_t write);

    };

    /// Свойства, анимируемые экземпляром графа: индекс в списке - индекс значения в AnimationPose. Свойство пишется,
    /// пока его вес в итоговой позе больше 0; когда вес падает до 0, свойству возвращается значение до анимации
    class SR_GRAPHICS_DLL_API AnimationPropertyBindings final : public SR_UTILS_NS::NonCopyable {
    public:
        /// Объект, от которого ищутся пути; смена объекта сбрасывает привязки
        void SetRoot(SR_UTILS_NS::SceneObject* pRoot);
        /// Значения неанимируемых сейчас свойств снимаются заново и вместе с остальными пишутся в reference pose
        /// с нулевым весом; привязки, зарегистрированные до конца кадра, дописываются в неё же
        void BeginFrame(AnimationPose& referencePose);
        /// Индекс значения свойства в позе, одно свойство - один индекс. SR_ID_INVALID - нет объекта, от которого искать
        SR_NODISCARD uint32_t Register(const AnimationPropertyCurve& curve);
        void Apply(const AnimationPose& pose);
        /// Возвращает анимируемым свойствам значения до анимации
        void Restore();

        SR_NODISCARD uint32_t GetCount() const noexcept { return static_cast<uint32_t>(m_entries.size()); }

    private:
        struct Entry {
            /// путь объекта, компонент и путь свойства через |
            SR_UTILS_NS::StringAtom name;
            SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> objectPath;
            SR_UTILS_NS::StringAtom component;
            SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> propertyPath;
            float_t reference = 0.f;
            bool isActive = false;
            bool isReported = false;

            /// найденный владелец действителен, пока жив и не менялась иерархия сцены; не найденный ищется каждый кадр
            SR_HTYPES_NS::WeakRef<SR_UTILS_NS::SceneObject> pObject;
            SR_HTYPES_NS::WeakRef<SR_UTILS_NS::Component> pComponent;
            uint64_t ownerRevision = SR_UINT64_MAX;
            SR_UTILS_NS::Vector<AnimationPropertySegmentCache> propertyCache;
        };

        SR_NODISCARD SR_UTILS_NS::SRClass* ResolveOwner(Entry& entry) const;
        SR_NODISCARD uint64_t GetHierarchyRevision() const;
        SR_NODISCARD bool ReadEntry(Entry& entry, float_t& value) const;
        void WriteEntry(Entry& entry, float_t value);

    private:
        SR_UTILS_NS::SceneObject* m_pRoot = nullptr;
        AnimationPose* m_pReferencePose = nullptr;
        SR_UTILS_NS::Vector<Entry> m_entries;
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, uint32_t> m_indices;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_PROPERTY_BINDING_H
