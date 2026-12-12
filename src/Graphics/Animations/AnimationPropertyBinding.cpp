//
// Created by Monika on 11.12.2026.
//

#include <Graphics/Animations/AnimationPropertyBinding.h>
#include <Graphics/Animations/AnimationProgram.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Utils/ECS/GameObject.h>
#include <Utils/ECS/Component.h>
#include <Utils/ECS/Transform.h>
#include <Utils/World/Scene.h>
#include <Utils/Reflection/Property.h>
#include <Utils/Reflection/Value.h>

#include <Codegen/AnimationPropertyBinding.generated.hpp>

namespace SR_ANIMATIONS_NS {
    void AnimationPropertyAccess::SplitPath(SR_UTILS_NS::StringAtom path, char separator, SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom>& segments) {
        segments.clear();

        const SR_UTILS_NS::StringView view = path.ToStringView();
        SR_UTILS_NS::SizeType begin = 0;

        while (begin <= view.size()) {
            SR_UTILS_NS::SizeType end = view.find(separator, begin);
            if (end == SR_UTILS_NS::StringView::npos) {
                end = view.size();
            }

            if (end > begin) {
                segments.emplace_back(SR_UTILS_NS::StringAtom(view.substr(begin, end - begin)));
            }

            begin = end + 1;
        }
    }

    const SR_UTILS_NS::Reflection::Property* AnimationPropertyAccess::FindProperty(const SR_UTILS_NS::SRClassMeta* pMeta, SR_UTILS_NS::StringAtom name) {
        if (!pMeta) {
            return nullptr;
        }

        for (auto&& property : pMeta->GetProperties()) {
            if (property.GetName() == name || property.GetSerializeName() == name) {
                return &property;
            }
        }

        for (auto&& pBase : pMeta->GetBaseMetas()) {
            if (auto&& pProperty = FindProperty(pBase, name)) {
                return pProperty;
            }
        }

        return nullptr;
    }

    bool AnimationPropertyAccess::Read(SR_UTILS_NS::SRClass& owner, std::span<const SR_UTILS_NS::StringAtom> path, float_t& value, std::span<AnimationPropertySegmentCache> cache) {
        return Access(owner, path, cache, &value, 0.f);
    }

    bool AnimationPropertyAccess::Write(SR_UTILS_NS::SRClass& owner, std::span<const SR_UTILS_NS::StringAtom> path, float_t value, std::span<AnimationPropertySegmentCache> cache) {
        return Access(owner, path, cache, nullptr, value);
    }

    bool AnimationPropertyAccess::Access(SR_UTILS_NS::SRClass& owner, std::span<const SR_UTILS_NS::StringAtom> path, std::span<AnimationPropertySegmentCache> cache,
        float_t* pRead, float_t write
    ) {
        if (!cache.empty() && cache.size() != path.size()) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("AnimationPropertyAccess::Access() : cache size does not match the property path!");
            return false;
        }

        constexpr uint32_t maxDepth = 8;

        struct Parent {
            const SR_UTILS_NS::Reflection::Property* pProperty = nullptr;
            SR_UTILS_NS::SRClass* pOwner = nullptr;
        };

        std::array<Parent, maxDepth> parents;
        uint32_t parentsCount = 0;

        SR_UTILS_NS::SRClass* pOwner = &owner;
        uint32_t index = 0;

        while (index < path.size()) {
            const SR_UTILS_NS::SRClassMeta* pMeta = pOwner->GetMeta();
            const SR_UTILS_NS::Reflection::Property* pProperty = nullptr;
            if (cache.empty()) {
                pProperty = FindProperty(pMeta, path[index]);
            }
            else {
                auto&& segment = cache[index];
                if (segment.pMeta != pMeta) {
                    segment.pMeta = pMeta;
                    segment.pProperty = FindProperty(pMeta, path[index]);
                }
                pProperty = segment.pProperty;
            }

            if (!pProperty) {
                return false;
            }

            ++index;

            if (index < path.size() && parentsCount < maxDepth) {
                const SR_UTILS_NS::Reflection::ValueRef reference = pProperty->GetRef(pOwner);
                if (auto&& pNested = reference ? reference.GetSRClass() : nullptr) {
                    parents[parentsCount++] = Parent { pProperty, pOwner };
                    pOwner = pNested;
                    continue;
                }
            }

            SR_UTILS_NS::Reflection::Value value = pProperty->Get(pOwner).Copy();
            SR_UTILS_NS::Reflection::ValueRef field = value.AsRef();

            for (; index < path.size() && field; ++index) {
                SR_UTILS_NS::Reflection::ValueRef next;
                const uint32_t fieldsCount = field.FieldCount();
                for (uint32_t i = 0; i < fieldsCount; ++i) {
                    if (field.FieldName(i) == path[index]) {
                        next = field.Field(i);
                        break;
                    }
                }
                field = next;
            }

            if (!field) {
                return false;
            }

            const SR_UTILS_NS::Reflection::TypeKind kind = field.GetTypeInfo().kind;
            const SR_UTILS_NS::SizeType size = SR_UTILS_NS::Reflection::GetTypeKindScalarSize(kind);
            if (size == 0) {
                return false;
            }

            if (pRead) {
                *pRead = AnimationScalar::Read(kind, field.Data());
                return true;
            }

            if (kind == SR_UTILS_NS::Reflection::TypeKind::Bool) {
                write = write >= 0.5f ? 1.f : 0.f;
            }

            alignas(8) uint64_t buffer = 0;
            AnimationScalar::Write(kind, write, &buffer);
            if (memcmp(&buffer, field.Data(), size) == 0) {
                return true;
            }

            memcpy(field.Data(), &buffer, size);
            /// сеттер кодогена только присваивает поле, @onChanged вызывается отдельно
            pProperty->Set(pOwner, value);
            pProperty->OnChanged(pOwner);

            for (uint32_t i = parentsCount; i-- > 0; ) {
                parents[i].pProperty->OnChanged(parents[i].pOwner);
            }

            return true;
        }

        return false;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationPropertyBindings::SetRoot(SR_UTILS_NS::SceneObject* pRoot) {
        if (m_pRoot == pRoot) {
            return;
        }

        Restore();

        m_pRoot = pRoot;
        m_entries.clear();
        m_indices.clear();
    }

    void AnimationPropertyBindings::BeginFrame(AnimationPose& referencePose) {
        m_pReferencePose = &referencePose;
        referencePose.SetCurvesCount(GetCount());

        for (uint32_t i = 0; i < m_entries.size(); ++i) {
            auto&& entry = m_entries[i];
            if (!entry.isActive) {
                float_t value = 0.f;
                if (ReadEntry(entry, value)) {
                    entry.reference = value;
                }
            }
            referencePose.SetCurve(i, entry.reference, 0.f);
        }
    }

    uint32_t AnimationPropertyBindings::Register(const AnimationPropertyCurve& curve) {
        if (!m_pRoot || curve.property.empty()) {
            return SR_ID_INVALID;
        }

        SR_UTILS_NS::String key;
        key += curve.path.ToStringView();
        key += "|";
        key += curve.component.ToStringView();
        key += "|";
        key += curve.property.ToStringView();

        const SR_UTILS_NS::StringAtom keyAtom(key);
        if (auto&& pIt = m_indices.find(keyAtom); pIt != m_indices.end()) {
            return pIt->second;
        }

        const auto index = static_cast<uint32_t>(m_entries.size());

        auto&& entry = m_entries.emplace_back();
        entry.name = keyAtom;
        AnimationPropertyAccess::SplitPath(curve.path, '/', entry.objectPath);
        AnimationPropertyAccess::SplitPath(curve.property, '.', entry.propertyPath);
        entry.component = curve.component;
        entry.propertyCache.resize(entry.propertyPath.size());

        float_t value = 0.f;
        if (ReadEntry(entry, value)) {
            entry.reference = value;
        }

        m_indices.emplace(keyAtom, index);

        if (m_pReferencePose) {
            m_pReferencePose->SetCurvesCount(GetCount());
            m_pReferencePose->SetCurve(index, entry.reference, 0.f);
        }

        return index;
    }

    bool AnimationPropertyAccess::IsTransform(SR_UTILS_NS::StringAtom component) {
        static const SR_UTILS_NS::StringAtom transformName = "Transform";
        return component == transformName;
    }

    SR_UTILS_NS::SceneObject* AnimationPropertyAccess::FindObject(SR_UTILS_NS::SceneObject* pRoot, std::span<const SR_UTILS_NS::StringAtom> objectPath) {
        SR_UTILS_NS::SceneObject* pObject = pRoot;
        for (auto&& name : objectPath) {
            if (!pObject) {
                return nullptr;
            }
            pObject = pObject->Find(name).Get();
        }
        return pObject;
    }

    SR_UTILS_NS::SRClass* AnimationPropertyAccess::GetOwner(SR_UTILS_NS::SceneObject* pObject, SR_UTILS_NS::StringAtom component) {
        if (!pObject || component.empty()) {
            return pObject;
        }

        if (IsTransform(component)) {
            auto&& pGameObject = dynamic_cast<SR_UTILS_NS::GameObject*>(pObject);
            if (!pGameObject) {
                return nullptr;
            }
            SR_HTYPES_NS::Ref<SR_UTILS_NS::Transform> pTransform = pGameObject->GetTransform();
            return pTransform.Get();
        }

        SR_UTILS_NS::Component* pComponent = pObject->GetComponent(component).Get();
        return pComponent;
    }

    SR_UTILS_NS::SRClass* AnimationPropertyAccess::FindOwner(SR_UTILS_NS::SceneObject* pRoot, std::span<const SR_UTILS_NS::StringAtom> objectPath, SR_UTILS_NS::StringAtom component) {
        return GetOwner(FindObject(pRoot, objectPath), component);
    }

    uint64_t AnimationPropertyBindings::GetHierarchyRevision() const {
        auto&& pScene = m_pRoot ? m_pRoot->GetScenePtr() : nullptr;
        return pScene ? pScene->GetHierarchyRevision() : 0;
    }

    SR_UTILS_NS::SRClass* AnimationPropertyBindings::ResolveOwner(Entry& entry) const {
        const bool isComponent = !entry.component.empty() && !AnimationPropertyAccess::IsTransform(entry.component);
        const uint64_t revision = GetHierarchyRevision();

        if (entry.ownerRevision != revision || entry.pObject.IsExpired() || (isComponent && entry.pComponent.IsExpired())) {
            SR_UTILS_NS::SceneObject* pObject = AnimationPropertyAccess::FindObject(m_pRoot, entry.objectPath);
            SR_UTILS_NS::Component* pComponent = pObject && isComponent ? pObject->GetComponent(entry.component).Get() : nullptr;

            entry.pObject = pObject;
            entry.pComponent = pComponent;
            entry.ownerRevision = pObject && (!isComponent || pComponent) ? revision : SR_UINT64_MAX;

            for (auto&& segment : entry.propertyCache) {
                segment = AnimationPropertySegmentCache();
            }

            if (entry.ownerRevision == SR_UINT64_MAX) {
                return nullptr;
            }
        }

        if (isComponent) {
            return entry.pComponent.Lock().Get();
        }

        return AnimationPropertyAccess::GetOwner(entry.pObject.Lock().Get(), entry.component);
    }

    bool AnimationPropertyBindings::ReadEntry(Entry& entry, float_t& value) const {
        auto&& pOwner = ResolveOwner(entry);
        return pOwner && AnimationPropertyAccess::Read(*pOwner, entry.propertyPath, value, entry.propertyCache);
    }

    void AnimationPropertyBindings::WriteEntry(Entry& entry, float_t value) {
        auto&& pOwner = ResolveOwner(entry);
        if (pOwner && AnimationPropertyAccess::Write(*pOwner, entry.propertyPath, value, entry.propertyCache)) {
            return;
        }

        if (!entry.isReported) {
            entry.isReported = true;
            SR_ERROR("AnimationPropertyBindings::WriteEntry() : animated property \"{}\" (object path | component | property) is not found or is not a number!", entry.name);
        }
    }

    void AnimationPropertyBindings::Apply(const AnimationPose& pose) {
        const uint32_t count = SR_MIN(GetCount(), pose.GetCurvesCount());
        auto&& values = pose.GetCurveValues();
        auto&& weights = pose.GetCurveWeights();

        for (uint32_t i = 0; i < count; ++i) {
            auto&& entry = m_entries[i];

            if (weights[i] > SR_FLT_EPSILON) {
                WriteEntry(entry, values[i]);
                entry.isActive = true;
                continue;
            }

            if (entry.isActive) {
                WriteEntry(entry, entry.reference);
                entry.isActive = false;
            }
        }
    }

    void AnimationPropertyBindings::Restore() {
        for (auto&& entry : m_entries) {
            if (entry.isActive) {
                WriteEntry(entry, entry.reference);
                entry.isActive = false;
            }
        }
    }
}
