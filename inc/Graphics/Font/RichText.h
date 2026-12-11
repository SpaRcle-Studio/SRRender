//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_RICH_TEXT_H
#define SR_ENGINE_GRAPHICS_RICH_TEXT_H

#include <Graphics/Font/TextStyle.h>

#include <Utils/Types/String.h>
#include <Utils/Types/Vector.h>

namespace SR_GTYPES_NS {
    /// Тег разметки, который не меняет вид текста: паузы, скорость печати и прочее, что разбирает игра.
    /// Границы - в графемах текста без тегов; у тега без закрывающего end равен begin.
    struct SR_GRAPHICS_DLL_API RichTextMarker : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    public:
        /// @property
        SR_UTILS_NS::String name;
        /// @property
        SR_UTILS_NS::String value;
        /// @property
        uint32_t begin = 0;
        /// @property
        uint32_t end = 0;
    };

    /// Разметка: <b>, <i>, <u>, <s>, <color=#RRGGBB> и #RRGGBBAA, <alpha=0.5>, <size=1.2> (множитель размера),
    /// <wave=амплитуда,частота,длина>, <shake=амплитуда,скорость>, закрытие </имя>. Вложенные цвета и размеры перемножаются.
    /// Прочие имена из строчных латинских букв становятся метками, << - сам знак <.
    class SR_GRAPHICS_DLL_API RichText {
    public:
        static void Parse(SR_UTILS_NS::StringView source, SR_UTILS_NS::String& text, SR_UTILS_NS::Vector<TextStyle>& styles, SR_UTILS_NS::Vector<RichTextMarker>& markers);
    };
}

#endif //SR_ENGINE_GRAPHICS_RICH_TEXT_H
