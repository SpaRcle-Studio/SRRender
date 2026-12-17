//
// Created by Monika on 30.10.2022.
//

#include <Graphics/Font/TextBuilder.h>
#include <Graphics/Font/Font.h>
#include <Graphics/Pipeline/TextureHelper.h>

#include <Utils/Localization/LocalizationManager.h>
#include <Utils/Localization/Encoding.h>
#include <Utils/Platform/Platform.h>

namespace SR_GRAPH_NS {
    TextBuilder::TextBuilder(TextBuilder::FontPtr pFont)
        : Super()
        , m_font(pFont)
    {
        if (m_font) {
            m_font->AddUsePoint();
        }
    }

    TextBuilder::~TextBuilder() {
        Clear();

        if (m_font) {
            m_font->RemoveUsePoint();
            m_font = nullptr;
        }
    }

    bool TextBuilder::Build(StringType text) {
        Clear();

        if (!m_font) {
            SR_ERROR("TextBuilder::Build() : font is nullptr!");
            return false;
        }

        InitFontSize();

        /// препроцессор текста
        for (uint32_t i = 0; i < static_cast<uint32_t>(text.size()); ++i) {
            if (auto&& iterator = PreProcess(text, i); iterator != SR_ID_INVALID) {
                text.erase(text.begin() + i, text.begin() + iterator);
            }
        }

        if (!ParseGlyphs(text)) {
            return false;
        }

        auto&& size = GetSize();
        if (size == 0) {
            SR_ERROR("TextBuilder::Build() : failed to calculate size!");
            return false;
        }

        m_textureData = new uint8_t[size];
        memset(m_textureData, 0, size);

        for (auto&& pGlyph : m_glyphs) {
            auto&& pGlyphImage = GlyphImage::Create(pGlyph, false);
            if (!pGlyphImage) {
                continue;
            }
            pGlyphImage->InsertTo(m_textureData, m_top, m_imageWidth, m_imageHeight, m_invertX, m_invertY);
        }

        if (m_debug) {
            for (auto&& pGlyph : m_glyphs) {
                auto&& pGlyphImage = GlyphImage::Create(pGlyph, false);
                if (!pGlyphImage) {
                    continue;
                }
                pGlyphImage->Debug(m_textureData, m_top, m_imageWidth, m_imageHeight, m_invertX, m_invertY);
            }

            for (uint32_t x = 0; x < m_imageWidth; ++x) {
                for (uint32_t y = 0; y < m_imageHeight; ++y) {
                    if (x != 0 && y != 0 && x + 1 != m_imageWidth && y + 1 != m_imageHeight) {
                        continue;
                    }

                    const uint32_t dst = x * 4 + y * m_imageWidth * 4;

                    *(m_textureData + dst + 0) = 255;
                    *(m_textureData + dst + 1) = 0;
                    *(m_textureData + dst + 2) = 0;
                    *(m_textureData + dst + 3) = 255;
                }
            }
        }

        return true;
    }

    uint32_t TextBuilder::PreProcess(const TextBuilder::StringType& text, uint32_t iterator) {
        if (!m_needParse) {
            return SR_ID_INVALID;
        }

        if (text[iterator] == '<') {
            const uint32_t pos = text.find('>', iterator);
            PreProcessImpl(text, iterator, pos);
            return pos;
        }

        return SR_ID_INVALID;
    }

    void TextBuilder::PreProcessImpl(const TextBuilder::StringType &text, uint32_t begin, uint32_t end) {

    }

    bool TextBuilder::ParseGlyphs(const StringType& text) {
    #ifdef SR_USE_FREETYPE
        SR_UTILS_NS::Optional<uint32_t> prevCode;

        /// Позиция текущего символа в формате 26.6
        int32_t posX = 0;

        int32_t bottom = 0;
        int32_t left = 0;

        uint32_t rowOffset = 0;

        for (auto&& code : text) {
            if (code == ' ') {
                posX += m_space << 6;
                prevCode = SR_UTILS_NS::NullOpt;
                continue;
            }

            if (code == '\n') {
                posX = 0;
                prevCode = SR_UTILS_NS::NullOpt;
                /// TODO: пока перенос строки сделан костыльно, нужно учитывать высоту предыдущей строки
                rowOffset += m_valign;
                continue;
            }

            auto&& glyph = m_font->GetGlyph(code, m_renderMode);
            if (!glyph) {
                continue;
            }

            Glyph::Ptr pGlyph = new Glyph(glyph, m_renderMode);

            if (m_kerning && prevCode.has_value()) {
                posX += m_font->GetKerning(prevCode.value(), code);
            }
            prevCode = code;
            
            if (posX == 0 && pGlyph->GetMetrics().left < 0) {
                posX += -pGlyph->GetMetrics().left << 6;
            }
            else {
                pGlyph->GetMetrics().posX = (posX >> 6) + pGlyph->GetMetrics().left;
            }

            pGlyph->GetMetrics().posY = -pGlyph->GetMetrics().top;

            posX += m_align << 6;
            posX += pGlyph->GetMetrics().advanceX >> 10;

            pGlyph->GetMetrics().posY += rowOffset;

            /// Вычисляем самую верхнюю позицию
            m_top = SR_MIN(m_top, pGlyph->GetMetrics().posY);
            /// Вычисляем самую левую позицию
            left = SR_MIN(left, pGlyph->GetMetrics().posX);
            /// Вычисляем самую нижнюю позицию
            bottom = SR_MAX(bottom, pGlyph->GetMetrics().posY + pGlyph->GetMetrics().height);

            m_imageWidth = SR_MAX(m_imageWidth, SR_ABS(pGlyph->GetPosX()) + pGlyph->GetWidth());

            m_glyphs.emplace_back(pGlyph);
        }

        for (auto&& pGlyph : m_glyphs) {
            pGlyph->GetMetrics().posY -= left;
        }

        if (m_glyphs.empty()) {
            return false;
        }

        m_imageHeight = bottom - m_top;

        return m_imageHeight * m_imageWidth > 0;
    #else
        SRHalt("TextBuilder::ParseGlyphs() : FreeType is not supported!");
        return false;
    #endif
    }

    void TextBuilder::Clear() {
        if (m_textureData) {
            SRFree(m_textureData);
            m_textureData = nullptr;
        }

        m_imageHeight = 0;
        m_imageWidth = 0;

        m_top = 0;

        m_glyphs.clear();
    }

    uint32_t TextBuilder::GetSize() const noexcept {
        return GetWidth() * GetHeight() * 4;
    }

    void TextBuilder::SetKerning(bool kerning) {
        m_kerning = kerning;
    }

    ImageFormat TextBuilder::GetColorFormat() const noexcept {  // NOLINT
        return ImageFormat::RGBA8_UNORM;
    }

    int32_t TextBuilder::CalculateTextWidth(const char* str) {
        Clear();

        if (!m_font) {
            return 0;
        }

        InitFontSize();

        /// препроцессор текста
        StringType text;
        SR_UTILS_NS::Localization::UtfToUtf<char32_t, char>(text, str);
        for (uint32_t i = 0; i < static_cast<uint32_t>(text.size()); ++i) {
            if (auto&& iterator = PreProcess(text, i); iterator != SR_ID_INVALID) {
                text.erase(text.begin() + i, text.begin() + iterator);
            }
        }

        if (!ParseGlyphs(text)) {
            return false;
        }

        return GetWidth();
    }

    bool TextBuilder::Build(const char* text) {
        StringType unicodeText;
        SR_UTILS_NS::Localization::UtfToUtf<char32_t, char>(unicodeText, text);
        return Build(std::move(unicodeText));
    }

    void TextBuilder::SetDebug(bool enabled) {
        m_debug = enabled;
    }

    void TextBuilder::InitFontSize() {
        const double_t dpi = SR_PLATFORM_NS::GetScreenDPI();
        m_font->SetCharSize(0, m_fontSize * 64, dpi, dpi);
    }
}
