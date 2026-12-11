//
// Created by Monika on 11.12.2026.
//

#include <Graphics/Font/RichText.h>

#include <Utils/Localization/Grapheme.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Types/StringScriptApi.h>

#include <Codegen/RichText.generated.hpp>

namespace SR_GTYPES_NS {
    namespace RichTextDetails {
        /// Открытый тег; позиции - байты текста без тегов
        struct Span {
            SR_UTILS_NS::StringView name;
            SR_UTILS_NS::StringView value;
            uint32_t begin = 0;
            uint32_t end = 0;
            bool isClosed = false;
        };

        static bool IsTagName(SR_UTILS_NS::StringView name) {
            for (auto&& symbol : name) {
                if (symbol < 'a' || symbol > 'z') {
                    return false;
                }
            }
            return !name.empty();
        }

        static float_t GetNumber(SR_UTILS_NS::StringView values, uint32_t index, float_t fallback) {
            for (uint32_t i = 0; i < index; ++i) {
                const auto comma = values.find(',');
                if (comma == SR_UTILS_NS::StringView::npos) {
                    return fallback;
                }
                values = values.substr(comma + 1);
            }
            return SR_UTILS_NS::StringScriptApi::ToFloat(values.substr(0, values.find(',')), fallback);
        }

        static bool ParseColor(SR_UTILS_NS::StringView value, SR_MATH_NS::FVector4& color) {
            if ((value.size() != 7 && value.size() != 9) || value[0] != '#') {
                return false;
            }

            uint32_t components[4] = { 0, 0, 0, 255 };
            for (uint32_t i = 1; i < value.size(); ++i) {
                const char symbol = value[i];
                uint32_t digit = 0;
                if (symbol >= '0' && symbol <= '9') {
                    digit = symbol - '0';
                }
                else if (symbol >= 'a' && symbol <= 'f') {
                    digit = symbol - 'a' + 10;
                }
                else if (symbol >= 'A' && symbol <= 'F') {
                    digit = symbol - 'A' + 10;
                }
                else {
                    return false;
                }

                auto&& component = components[(i - 1) / 2];
                component = i % 2 == 1 ? digit * 16 : component + digit;
            }

            color = SR_MATH_NS::FVector4(
                static_cast<float_t>(components[0]) / 255.f, static_cast<float_t>(components[1]) / 255.f,
                static_cast<float_t>(components[2]) / 255.f, static_cast<float_t>(components[3]) / 255.f
            );
            return true;
        }

        /// false - тег не меняет вид текста
        static bool MakeStyle(const Span& span, TextStyle& style) {
            if (span.name == SR_UTILS_NS::StringView("b")) {
                style.bold = true;
            }
            else if (span.name == SR_UTILS_NS::StringView("i")) {
                style.italic = true;
            }
            else if (span.name == SR_UTILS_NS::StringView("u")) {
                style.underline = true;
            }
            else if (span.name == SR_UTILS_NS::StringView("s")) {
                style.strike = true;
            }
            else if (span.name == SR_UTILS_NS::StringView("color")) {
                if (!ParseColor(span.value, style.color)) {
                    SR_WARN("RichText::Parse() : invalid color '{}'", span.value);
                }
            }
            else if (span.name == SR_UTILS_NS::StringView("alpha")) {
                style.color.w = GetNumber(span.value, 0, 1.f);
            }
            else if (span.name == SR_UTILS_NS::StringView("size")) {
                const float_t size = GetNumber(span.value, 0, 1.f);
                style.relativeSize = size > 0.f ? size : 1.f;
            }
            else if (span.name == SR_UTILS_NS::StringView("wave")) {
                style.customData0 = SR_MATH_NS::FVector4(GetNumber(span.value, 0, 5.f), GetNumber(span.value, 1, 2.f), GetNumber(span.value, 2, 20.f), 0.f);
            }
            else if (span.name == SR_UTILS_NS::StringView("shake")) {
                style.customData1 = SR_MATH_NS::FVector4(GetNumber(span.value, 0, 1.5f), GetNumber(span.value, 1, 50.f), 0.f, 0.f);
            }
            else {
                return false;
            }
            return true;
        }

        /// Номер первой графемы, которая начинается не раньше байта offset
        static uint32_t GetGrapheme(const SR_UTILS_NS::Vector<SR_UTILS_NS::Localization::GraphemeCodepoint>& codepoints, uint32_t count, uint32_t offset) {
            for (auto&& codepoint : codepoints) {
                if (codepoint.byteOffset >= offset) {
                    return codepoint.grapheme;
                }
            }
            return count;
        }
    }

    void RichText::Parse(SR_UTILS_NS::StringView source, SR_UTILS_NS::String& text, SR_UTILS_NS::Vector<TextStyle>& styles, SR_UTILS_NS::Vector<RichTextMarker>& markers) {
        SR_TRACY_ZONE;

        text.clear();
        styles.clear();
        markers.clear();

        SR_UTILS_NS::Vector<RichTextDetails::Span> spans;
        SR_UTILS_NS::SizeType copied = 0;

        for (SR_UTILS_NS::SizeType i = 0; i < source.size(); ++i) {
            if (source[i] != '<') {
                continue;
            }

            if (i + 1 < source.size() && source[i + 1] == '<') {
                text += source.substr(copied, i - copied);
                copied = ++i;
                continue;
            }

            const auto closing = source.find('>', i);
            if (closing == SR_UTILS_NS::StringView::npos) {
                break;
            }

            const SR_UTILS_NS::StringView tag = source.substr(i + 1, closing - i - 1);
            const bool isClosing = tag.starts_with('/');
            const auto equal = tag.find('=');
            const SR_UTILS_NS::StringView name = isClosing ? tag.substr(1) : tag.substr(0, equal);
            if (!RichTextDetails::IsTagName(name)) {
                continue;
            }

            text += source.substr(copied, i - copied);
            copied = closing + 1;
            i = closing;

            const auto position = static_cast<uint32_t>(text.size());
            if (!isClosing) {
                const SR_UTILS_NS::StringView value = equal == SR_UTILS_NS::StringView::npos ? SR_UTILS_NS::StringView() : tag.substr(equal + 1);
                spans.emplace_back(RichTextDetails::Span{ name, value, position, position, false });
                continue;
            }

            for (auto index = static_cast<int64_t>(spans.size()) - 1; index >= 0; --index) {
                auto&& span = spans[index];
                if (!span.isClosed && span.name == name) {
                    span.end = position;
                    span.isClosed = true;
                    break;
                }
            }
        }

        if (copied < source.size()) {
            text += source.substr(copied);
        }

        if (spans.empty()) {
            return;
        }

        SR_UTILS_NS::Vector<SR_UTILS_NS::Localization::GraphemeCodepoint> codepoints;
        uint32_t count = 0;
        if (!SR_UTILS_NS::Localization::DecodeGraphemes(text.ToStringView(), codepoints, count)) {
            return;
        }

        for (auto&& span : spans) {
            const uint32_t begin = RichTextDetails::GetGrapheme(codepoints, count, span.begin);

            TextStyle style;
            if (!RichTextDetails::MakeStyle(span, style)) {
                RichTextMarker marker;
                marker.name = span.name;
                marker.value = span.value;
                marker.begin = begin;
                marker.end = RichTextDetails::GetGrapheme(codepoints, count, span.end);
                markers.emplace_back(std::move(marker));
                continue;
            }

            style.begin = begin;
            style.end = span.isClosed ? RichTextDetails::GetGrapheme(codepoints, count, span.end) : count;
            if (style.begin < style.end) {
                styles.emplace_back(style);
            }
        }
    }
}
