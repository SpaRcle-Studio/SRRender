//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationParameters.h>

#include <Codegen/AnimationParameters.generated.hpp>

namespace SR_ANIMATIONS_NS {
    void AnimationParameterValues::Build(const SR_UTILS_NS::Vector<AnimationParameter>& declarations) {
        SR_TRACY_ZONE;

        SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> names;
        SR_UTILS_NS::Vector<AnimationParameterType> types;
        SR_UTILS_NS::Vector<Value> values;
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, uint32_t> indices;

        names.reserve(declarations.size());
        types.reserve(declarations.size());
        values.reserve(declarations.size());

        for (auto&& declaration : declarations) {
            if (declaration.name.empty() || indices.count(declaration.name)) {
                SR_WARN("AnimationParameterValues::Build() : empty or duplicate parameter name \"{}\" is skipped!", declaration.name);
                continue;
            }

            Value value = { };
            switch (declaration.type) {
                case AnimationParameterType::Bool: value.boolValue = declaration.defaultBool; break;
                case AnimationParameterType::Int: value.intValue = declaration.defaultInt; break;
                case AnimationParameterType::Float: value.floatValue = declaration.defaultFloat; break;
                case AnimationParameterType::Trigger: value.boolValue = false; break;
                default: break;
            }

            if (auto&& pIt = m_indices.find(declaration.name); pIt != m_indices.end() && m_types[pIt->second] == declaration.type) {
                value = m_values[pIt->second];
            }

            indices.emplace(declaration.name, static_cast<uint32_t>(names.size()));
            names.emplace_back(declaration.name);
            types.emplace_back(declaration.type);
            values.emplace_back(value);
        }

        m_names = std::move(names);
        m_types = std::move(types);
        m_values = std::move(values);
        m_indices = std::move(indices);
        m_reportedNames.clear();
        m_isInvalidIdReported = false;
        ++m_generation;
    }

    uint32_t AnimationParameterValues::FindReadable(SR_UTILS_NS::StringAtom name, AnimationParameterType type) const {
        const uint32_t id = Find(name);
        if (id == InvalidId) {
            ReportOnce(name, "parameter is not declared in the graph");
            return InvalidId;
        }

        const bool isBoolLike = type == AnimationParameterType::Bool || type == AnimationParameterType::Trigger;
        const bool isSameKind = m_types[id] == type || (isBoolLike && (m_types[id] == AnimationParameterType::Bool || m_types[id] == AnimationParameterType::Trigger));
        if (!isSameKind) {
            ReportOnce(name, "parameter has another type");
            return InvalidId;
        }

        return id;
    }

    float_t AnimationParameterValues::GetNumber(uint32_t id) const noexcept {
        switch (m_types[id]) {
            case AnimationParameterType::Bool:
            case AnimationParameterType::Trigger:
                return m_values[id].boolValue ? 1.f : 0.f;
            case AnimationParameterType::Int:
                return static_cast<float_t>(m_values[id].intValue);
            case AnimationParameterType::Float:
                return m_values[id].floatValue;
            default:
                return 0.f;
        }
    }

    uint32_t AnimationParameterValues::Find(SR_UTILS_NS::StringAtom name) const {
        if (auto&& pIt = m_indices.find(name); pIt != m_indices.end()) {
            return pIt->second;
        }
        return InvalidId;
    }

    uint32_t AnimationParameterValues::FindTyped(SR_UTILS_NS::StringAtom name, AnimationParameterType type) const {
        const uint32_t id = Find(name);
        if (id == InvalidId) {
            ReportOnce(name, "parameter is not declared in the graph");
            return InvalidId;
        }

        if (m_types[id] != type) {
            ReportOnce(name, "parameter has another type");
            return InvalidId;
        }

        return id;
    }

    bool AnimationParameterValues::IsTyped(uint32_t id, AnimationParameterType type) const {
        if (id >= m_values.size()) {
            if (!m_isInvalidIdReported) {
                m_isInvalidIdReported = true;
                SR_WARN("AnimationParameterValues::IsTyped() : parameter id {} is out of range!", id);
            }
            return false;
        }

        if (m_types[id] != type) {
            ReportOnce(m_names[id], "parameter has another type");
            return false;
        }

        return true;
    }

    void AnimationParameterValues::ReportOnce(SR_UTILS_NS::StringAtom name, SR_UTILS_NS::StringView message) const {
        if (m_reportedNames.insert(name).second) {
            SR_WARN("AnimationParameterValues::ReportOnce() : \"{}\" - {}!", name, message);
        }
    }

    SR_UTILS_NS::Optional<bool> AnimationParameterValues::GetBool(SR_UTILS_NS::StringAtom name) const {
        const uint32_t id = Find(name);
        if (id == InvalidId) {
            ReportOnce(name, "parameter is not declared in the graph");
            return SR_UTILS_NS::Optional<bool>();
        }

        if (m_types[id] != AnimationParameterType::Bool && m_types[id] != AnimationParameterType::Trigger) {
            ReportOnce(name, "parameter has another type");
            return SR_UTILS_NS::Optional<bool>();
        }

        return m_values[id].boolValue;
    }

    SR_UTILS_NS::Optional<int32_t> AnimationParameterValues::GetInt(SR_UTILS_NS::StringAtom name) const {
        const uint32_t id = FindTyped(name, AnimationParameterType::Int);
        return id == InvalidId ? SR_UTILS_NS::Optional<int32_t>() : SR_UTILS_NS::Optional<int32_t>(m_values[id].intValue);
    }

    SR_UTILS_NS::Optional<float_t> AnimationParameterValues::GetFloat(SR_UTILS_NS::StringAtom name) const {
        const uint32_t id = FindTyped(name, AnimationParameterType::Float);
        return id == InvalidId ? SR_UTILS_NS::Optional<float_t>() : SR_UTILS_NS::Optional<float_t>(m_values[id].floatValue);
    }

    bool AnimationParameterValues::SetBool(SR_UTILS_NS::StringAtom name, bool value) {
        const uint32_t id = FindTyped(name, AnimationParameterType::Bool);
        return id != InvalidId && SetBool(id, value);
    }

    bool AnimationParameterValues::SetInt(SR_UTILS_NS::StringAtom name, int32_t value) {
        const uint32_t id = FindTyped(name, AnimationParameterType::Int);
        return id != InvalidId && SetInt(id, value);
    }

    bool AnimationParameterValues::SetFloat(SR_UTILS_NS::StringAtom name, float_t value) {
        const uint32_t id = FindTyped(name, AnimationParameterType::Float);
        return id != InvalidId && SetFloat(id, value);
    }

    bool AnimationParameterValues::SetTrigger(SR_UTILS_NS::StringAtom name) {
        const uint32_t id = FindTyped(name, AnimationParameterType::Trigger);
        if (id == InvalidId) {
            return false;
        }
        m_values[id].boolValue = true;
        return true;
    }

    bool AnimationParameterValues::ResetTrigger(SR_UTILS_NS::StringAtom name) {
        const uint32_t id = FindTyped(name, AnimationParameterType::Trigger);
        if (id == InvalidId) {
            return false;
        }
        m_values[id].boolValue = false;
        return true;
    }

    bool AnimationParameterValues::SetBool(uint32_t id, bool value) {
        if (!IsTyped(id, AnimationParameterType::Bool)) {
            return false;
        }
        m_values[id].boolValue = value;
        return true;
    }

    bool AnimationParameterValues::SetInt(uint32_t id, int32_t value) {
        if (!IsTyped(id, AnimationParameterType::Int)) {
            return false;
        }
        m_values[id].intValue = value;
        return true;
    }

    bool AnimationParameterValues::SetFloat(uint32_t id, float_t value) {
        if (!IsTyped(id, AnimationParameterType::Float)) {
            return false;
        }
        m_values[id].floatValue = value;
        return true;
    }
}
