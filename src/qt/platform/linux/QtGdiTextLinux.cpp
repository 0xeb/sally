// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtGdiText.h"
#include "../QtPlatformServices.h"

#include "../../mainwindow/QtMainFrameSpec.h"
#include "../../../common/text/ScriptItems.h"
#include "../../../common/ui/CompactPathText.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QFont>
#include <QGlyphRun>
#include <QHash>
#include <QImage>
#include <QRawFont>
#include <QTextLayout>
#include <QTextOption>

#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_LCD_FILTER_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_TAGS_H

#include <hb-ft.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
namespace
{
constexpr FT_Int32 LoadMetrics = FT_LOAD_IGNORE_GLOBAL_ADVANCE_WIDTH | FT_LOAD_NO_BITMAP | FT_LOAD_PEDANTIC;
constexpr FT_Int32 LoadLcd = LoadMetrics | FT_LOAD_TARGET_LCD;

int GrayChannel(int background, int ink, int coverage)
{
    constexpr int intensity[] = {0, 77, 104, 124, 140, 154, 167, 178, 189, 199, 208, 217, 225, 233, 240, 248, 255};
    const int level = coverage * 17 / 256;
    if (level <= 1 || background == ink)
        return background;
    if (background > ink)
    {
        const int light = (255 - ink) * intensity[16 - level] / 255;
        return ink + (background - ink) * light / (255 - ink);
    }
    const int dark = ink - ink * intensity[level] / 255;
    return ink - (ink - background) * dark / ink;
}

unsigned BigEndian16(const unsigned char* p)
{
    return (p[0] << 8) | p[1];
}

std::wstring ProcessPrefixes(const std::wstring& text, int& prefixOffset)
{
    std::wstring out;
    prefixOffset = -1;
    size_t i = 0;
    while (i < text.size())
    {
        const size_t left = text.size() - i;
        if (left <= 1)
        {
            out += text[i++];
            continue;
        }
        if (text[i] == L'&' || text[i] == 0x1E)
        {
            i++;
            if (text[i] == L'&')
            {
                out += text[i++];
            }
            else
            {
                prefixOffset = static_cast<int>(out.size());
            }
        }
        else if (text[i] == 0x1F)
        {
            i += 2;
        }
        else
        {
            out += text[i++];
        }
    }
    return out;
}

bool NeedsShaping(const std::wstring& text)
{
    for (wchar_t c : text)
    {
        if ((c >= 0x0590 && c <= 0x08FF) || (c >= 0x0900 && c <= 0x0FFF) || (c >= 0xFB1D && c <= 0xFDFF) ||
            (c >= 0xFE70 && c <= 0xFEFF))
        {
            return true;
        }
    }
    return false;
}

bool GdiReorders(const std::wstring& text)
{
    for (wchar_t c : text)
    {
        if ((c >= 0x0900 && c <= 0x0FFF) || (c >= 0x1CD0 && c <= 0x1CFF) || (c >= 0xA840 && c <= 0xA8FF))
            return true;
        const QChar::Direction d = QChar(static_cast<char16_t>(c)).direction();
        if (d == QChar::DirR || d == QChar::DirAL || d == QChar::DirRLE || d == QChar::DirRLO)
            return true;
    }
    return false;
}

QString WithArabicPresentationFallback(const QString& text, const QFont& font)
{
    static const QHash<char16_t, char16_t> isolatedForms = [] {
        QHash<char16_t, char16_t> forms;
        for (char16_t c = 0xFE70; c <= 0xFEFC; c++)
        {
            const QChar q(c);
            if (q.decompositionTag() == QChar::Isolated && q.decomposition().size() == 1)
            {
                forms.insert(q.decomposition()[0].unicode(), c);
            }
        }
        return forms;
    }();
    auto neighbour = [&](qsizetype i, int step) {
        for (i += step; i >= 0 && i < text.size(); i += step)
        {
            if (text[i].joiningType() != QChar::Joining_Transparent)
            {
                return text[i].joiningType();
            }
        }
        return QChar::Joining_None;
    };
    auto rightJoinCausing = [](QChar::JoiningType t) {
        return t == QChar::Joining_Left || t == QChar::Joining_Dual || t == QChar::Joining_Causing;
    };
    auto leftJoinCausing = [](QChar::JoiningType t) {
        return t == QChar::Joining_Right || t == QChar::Joining_Dual || t == QChar::Joining_Causing;
    };
    auto isolatedGlyph = [&](char16_t c) {
        QTextLayout layout(QString(QChar(c)), font);
        layout.beginLayout();
        layout.createLine();
        layout.endLayout();
        const auto runs = layout.glyphRuns();
        return runs.isEmpty() || runs.first().glyphIndexes().isEmpty() ? 0u : runs.first().glyphIndexes().first();
    };
    const QRawFont raw = QRawFont::fromFont(font);
    QString out = text;
    for (qsizetype i = 0; i < text.size(); i++)
    {
        const char16_t c = text[i].unicode();
        const auto form = isolatedForms.constFind(c);
        if (c < 0x0600 || c > 0x06FF || form == isolatedForms.cend())
        {
            continue;
        }
        const QChar::JoiningType type = text[i].joiningType();
        const bool right = rightJoinCausing(neighbour(i, -1));
        const bool left = leftJoinCausing(neighbour(i, +1));
        if ((type == QChar::Joining_Right && right) || (type == QChar::Joining_Left && left) ||
            (type == QChar::Joining_Dual && (left || right)))
        {
            continue;
        }
        const auto nominal = raw.glyphIndexesForString(QString(QChar(c)));
        const auto presentation = raw.glyphIndexesForString(QString(QChar(*form)));
        if (nominal.size() == 1 && presentation.size() == 1 && presentation[0] != 0 &&
            presentation[0] != nominal[0] && isolatedGlyph(c) == nominal[0])
        {
            out[i] = QChar(*form);
        }
    }
    return out;
}

QByteArray SystemFontsConf()
{
#ifdef __APPLE__
    static const QByteArray conf = [] {
        const QByteArray file = (QtPlatformDataDirectory() + QStringLiteral("/fonts/fonts.conf")).toUtf8();
        if (std::getenv("FONTCONFIG_FILE") == nullptr && std::getenv("FONTCONFIG_PATH") == nullptr)
            setenv("FONTCONFIG_FILE", file.constData(), 0);
        return file;
    }();
    return conf;
#else
    return QByteArrayLiteral("/etc/fonts/fonts.conf");
#endif
}

struct LinkEntry
{
    const char* file;
    const char* family;
};

const LinkEntry kSystemLink[] = {
    {"NotoSansCJK-Regular.ttc", "Noto Sans CJK JP"},
    {"NotoSans-Regular.ttf", "Noto Sans"},
    {"DejaVuSans.ttf", "DejaVu Sans"},
};
const LinkEntry kDefaultLinks[] = {
    {"", "MS UI Gothic"}, {"", "SimSun"}, {"", "Gulim"}, {"", "PMingLiU"}, {"", "Microsoft Sans Serif"},
};

struct FontFile
{
    std::string file;
    int index = 0;
};

class LinkedFonts
{
public:
    static LinkedFonts& Get()
    {
        static LinkedFonts fonts;
        return fonts;
    }

    const std::vector<FontFile>& Children() const { return children_; }
    FcConfig* SystemConfig() const { return config_; }

    bool Fallback(char32_t c, FontFile& out)
    {
        if (sorted_ == nullptr)
            return false;
        auto cached = fallback_.find(c);
        if (cached == fallback_.end())
        {
            FontFile found;
            for (int pass = 0; pass < 2 && found.file.empty(); pass++)
            for (int i = 0; i < sorted_->nfont; i++)
            {
                FcCharSet* charset = nullptr;
                FcChar8* file = nullptr;
                FcBool scalable = FcFalse;
                if (FcPatternGetCharSet(sorted_->fonts[i], FC_CHARSET, 0, &charset) != FcResultMatch ||
                    !FcCharSetHasChar(charset, c) ||
                    FcPatternGetString(sorted_->fonts[i], FC_FILE, 0, &file) != FcResultMatch)
                    continue;
                FcBool outline = FcFalse, color = FcFalse;
                const bool isColor = FcPatternGetBool(sorted_->fonts[i], FC_COLOR, 0, &color) == FcResultMatch && color;
                if (pass == 0 &&
                    ((FcPatternGetBool(sorted_->fonts[i], FC_SCALABLE, 0, &scalable) == FcResultMatch && !scalable) ||
                     (FcPatternGetBool(sorted_->fonts[i], FC_OUTLINE, 0, &outline) == FcResultMatch && !outline) || isColor))
                    continue;
                if (pass == 1 && !isColor)
                    continue;
                found.file = reinterpret_cast<const char*>(file);
                FcPatternGetInteger(sorted_->fonts[i], FC_INDEX, 0, &found.index);
                break;
            }
            cached = fallback_.emplace(c, found).first;
        }
        out = cached->second;
        return !out.file.empty();
    }

private:
    ~LinkedFonts()
    {
        if (sorted_ != nullptr)
            FcFontSetDestroy(sorted_);
        if (config_ != nullptr)
            FcConfigDestroy(config_);
    }

    LinkedFonts()
    {
        config_ = FcConfigCreate();
        if (config_ == nullptr ||
            !FcConfigParseAndLoad(config_, reinterpret_cast<const FcChar8*>(SystemFontsConf().constData()), FcTrue) ||
            !FcConfigBuildFonts(config_))
            return;
        for (const LinkEntry& e : kSystemLink)
            Add(e);
        for (const LinkEntry& e : kDefaultLinks)
            Add(e);
        const QByteArray symbols =
            (QCoreApplication::applicationDirPath() + QStringLiteral("/../fonts/NotoSansSymbols2-Regular.ttf")).toUtf8();
        if (QFile::exists(QString::fromUtf8(symbols)))
            FcConfigAppFontAddFile(config_, reinterpret_cast<const FcChar8*>(symbols.constData()));
        FcPattern* pattern = FcPatternCreate();
        FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8*>("Tahoma"));
        FcConfigSubstitute(config_, pattern, FcMatchPattern);
        FcDefaultSubstitute(pattern);
        FcResult result = FcResultNoMatch;
        sorted_ = FcFontSort(config_, pattern, FcFalse, nullptr, &result);
        FcPatternDestroy(pattern);
    }

    void Add(const LinkEntry& e)
    {
        FcPattern* pattern = FcPatternCreate();
        FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8*>(e.family));
        FcObjectSet* objects = FcObjectSetBuild(FC_FILE, FC_INDEX, FC_FAMILY, nullptr);
        if (FcFontSet* list = FcFontList(config_, pattern, objects))
        {
            for (int i = 0; i < list->nfont; i++)
            {
                FcChar8* file = nullptr;
                if (FcPatternGetString(list->fonts[i], FC_FILE, 0, &file) != FcResultMatch)
                    continue;
                const std::string path = reinterpret_cast<const char*>(file);
                const std::string base = path.substr(path.find_last_of('/') + 1);
                if (*e.file != 0 && QString::fromStdString(base).compare(QString::fromUtf8(e.file), Qt::CaseInsensitive) != 0)
                    continue;
                FontFile f;
                f.file = path;
                FcPatternGetInteger(list->fonts[i], FC_INDEX, 0, &f.index);
                children_.push_back(f);
                break;
            }
            FcFontSetDestroy(list);
        }
        FcObjectSetDestroy(objects);
        FcPatternDestroy(pattern);
    }

    FcConfig* config_ = nullptr;
    FcFontSet* sorted_ = nullptr;
    std::vector<FontFile> children_;
    std::map<char32_t, FontFile> fallback_;
};

struct Glyph
{
    FT_Face face;
    FT_UInt index;
    double scale = 1.0;
};

using GlyphLookup = std::function<Glyph(wchar_t)>;
using LinkedShaper = std::function<std::vector<Glyph>(const std::wstring&)>;

std::vector<Glyph> GlyphsToDraw(FT_Face face, const std::wstring& text, const QFont& font, const GlyphLookup& lookup,
                                const LinkedShaper& shapeLinked = {})
{
    std::vector<Glyph> glyphs;
    if (!NeedsShaping(text))
    {
        for (wchar_t c : text)
        {
            glyphs.push_back(lookup(c));
        }
        return glyphs;
    }
    bool lacking = false;
    for (wchar_t c : text)
        if (c >= 32 && FT_Get_Char_Index(face, c) == 0)
            lacking = true;
    const QString shaped = WithArabicPresentationFallback(QString::fromStdWString(text), font);
    QTextLayout layout(shaped, font);
    QTextOption option;
    option.setTextDirection(Qt::LeftToRight);
    option.setWrapMode(QTextOption::NoWrap);
    layout.setTextOption(option);
    layout.beginLayout();
    layout.createLine();
    layout.endLayout();
    struct Placed
    {
        qreal x;
        FT_UInt glyph;
        bool rightToLeft;
    };
    std::vector<Placed> visual;
    std::vector<std::pair<qreal, Glyph>> linked;
    QByteArray faceHead;
    FT_ULong headLength = 0;
    if (FT_Load_Sfnt_Table(face, TTAG_head, 0, nullptr, &headLength) == 0 && headLength > 0)
    {
        faceHead.resize(static_cast<qsizetype>(headLength));
        if (FT_Load_Sfnt_Table(face, TTAG_head, 0, reinterpret_cast<FT_Byte*>(faceHead.data()), &headLength) != 0)
            faceHead.clear();
    }
    const auto isFace = [&faceHead](const QGlyphRun& run)
    {
        return !faceHead.isEmpty() && run.rawFont().fontTable("head") == faceHead;
    };
    const auto shapedRuns = layout.glyphRuns();
    if (!lacking && !std::all_of(shapedRuns.begin(), shapedRuns.end(), isFace))
    {
        if (shapedRuns.size() == 1 && shapeLinked)
        {
            auto resolved = shapeLinked(text);
            if (!resolved.empty())
                return resolved;
        }
        lacking = true;
    }
    if (!lacking)
    {
        for (const QGlyphRun& run : shapedRuns)
        {
            const auto indexes = run.glyphIndexes();
            const auto positions = run.positions();
            for (qsizetype i = 0; i < indexes.size(); i++)
            {
                visual.push_back({positions[i].x(), indexes[i], run.isRightToLeft()});
            }
        }
    }
    else
    {
        std::set<std::pair<qreal, FT_UInt>> seen;
        auto lacks = [face](wchar_t c) { return c >= 32 && FT_Get_Char_Index(face, c) == 0; };
        int at = 0;
        for (size_t i = 0; i < text.size(); i++)
        {
            const wchar_t c = text[i];
            const int units = c > 0xFFFF ? 2 : 1;
            const auto runs = layout.glyphRuns(at, units);
            if (lacks(c))
            {
                size_t end = i + 1;
                int endAt = at + units;
                while (end < text.size() && lacks(text[end]))
                    endAt += text[end++] > 0xFFFF ? 2 : 1;
                const std::vector<Glyph> run = shapeLinked ? shapeLinked(text.substr(i, end - i)) : std::vector<Glyph>();
                if (!run.empty())
                {
                    const QTextLine line = layout.lineAt(0);
                    qreal left = std::min(line.cursorToX(at), line.cursorToX(endAt));
                    bool any = false;
                    for (const QGlyphRun& laid : layout.glyphRuns(at, endAt - at))
                        for (const QPointF& p : laid.positions())
                        {
                            left = any ? std::min(left, p.x()) : p.x();
                            any = true;
                        }
                    for (size_t g = 0; g < run.size(); g++)
                        linked.push_back({left + static_cast<qreal>(g) * 1e-6, run[g]});
                    at = endAt;
                    i = end - 1;
                    continue;
                }
                qreal x = layout.lineAt(0).cursorToX(at);
                for (const QGlyphRun& run : runs)
                    if (!run.positions().isEmpty())
                        x = run.positions().front().x();
                linked.push_back({x, lookup(c)});
            }
            else
            {
                bool placed = false;
                for (const QGlyphRun& run : runs)
                {
                    if (!isFace(run))
                        continue;
                    placed = true;
                    const auto indexes = run.glyphIndexes();
                    const auto positions = run.positions();
                    for (qsizetype i = 0; i < indexes.size(); i++)
                        if (seen.insert({positions[i].x(), indexes[i]}).second)
                            visual.push_back({positions[i].x(), indexes[i], run.isRightToLeft()});
                }
                if (!placed)
                {
                    qreal x = layout.lineAt(0).cursorToX(at);
                    bool rightToLeft = false;
                    for (const QGlyphRun& run : runs)
                        if (!run.positions().isEmpty())
                        {
                            x = run.positions().front().x();
                            rightToLeft = run.isRightToLeft();
                        }
                    visual.push_back({x, FT_Get_Char_Index(face, c), rightToLeft});
                }
            }
            at += units;
        }
    }
    std::stable_sort(visual.begin(), visual.end(), [](const Placed& a, const Placed& b) { return a.x < b.x; });
    auto isMark = [face](FT_UInt glyph) {
        return FT_Load_Glyph(face, glyph, LoadMetrics) == 0 && face->glyph->metrics.horiAdvance == 0;
    };
    for (qsizetype at = shaped.size(); at-- > 0;)
    {
        if (shaped[at].category() != QChar::Mark_NonSpacing)
            continue;
        for (const QGlyphRun& run : layout.glyphRuns(at, 1))
        {
            if (!run.isRightToLeft() || !isFace(run))
                continue;
            const auto indexes = run.glyphIndexes();
            const auto positions = run.positions();
            auto base = visual.end();
            for (qsizetype i = 0; i < indexes.size(); i++)
                if (!isMark(indexes[i]))
                {
                    base = std::find_if(visual.begin(), visual.end(), [&](const Placed& p) {
                        return p.glyph == indexes[i] && p.x == positions[i].x();
                    });
                    break;
                }
            if (base == visual.end())
                continue;
            const Placed clusterBase = *base;
            for (qsizetype i = 0; i < indexes.size(); i++)
                if (isMark(indexes[i]))
                {
                    auto mark = std::find_if(visual.begin(), visual.end(), [&](const Placed& p) {
                        return p.glyph == indexes[i] && p.x == positions[i].x();
                    });
                    if (mark == visual.end())
                        continue;
                    const Placed placed = *mark;
                    visual.erase(mark);
                    base = std::find_if(visual.begin(), visual.end(), [&](const Placed& p) {
                        return p.glyph == clusterBase.glyph && p.x == clusterBase.x;
                    });
                    visual.insert(base, placed);
                }
        }
    }
    if (linked.empty())
    {
        for (const Placed& v : visual)
        {
            glyphs.push_back({face, v.glyph});
        }
        return glyphs;
    }
    std::vector<std::pair<qreal, Glyph>> all = linked;
    for (const Placed& v : visual)
        all.push_back({v.x, Glyph{face, v.glyph}});
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& g : all)
        glyphs.push_back(g.second);
    return glyphs;
}
}

struct QtGdiText::Impl
{
    FT_Library library = nullptr;
    FT_Face face = nullptr;
    QFont font;
    QtGdiTextMetrics metrics;
    bool grayscale = false;
    int ppem = 0;
    struct Child
    {
        FontFile file;
        FT_Face face = nullptr;
        bool tried = false;
        double scale = 1.0;
    };
    struct CachedLcdGlyph
    {
        bool valid = false;
        bool hasBitmap = false;
        int width = 0;
        int height = 0;
        int originX = 0;
        int originY = 0;
        int lcdAdvance = 0;
        int metricAdvance = 0;
        std::vector<unsigned> cell;
    };
    mutable std::vector<Child> children;
    mutable std::map<wchar_t, Glyph> looked;
    mutable std::map<std::pair<FT_Face, FT_UInt>, int> advances;
    mutable std::map<std::pair<FT_Face, FT_UInt>, CachedLcdGlyph> lcdCache;
    mutable bool asciiReady = false;
    mutable FT_UInt asciiGlyphs[128]{};
    mutable int asciiAdvances[128]{};
    mutable std::map<FT_Face, hb_font_t*> shapers;

    ~Impl()
    {
        for (auto& s : shapers)
            hb_font_destroy(s.second);
        for (Child& c : children)
            if (c.face != nullptr)
                FT_Done_Face(c.face);
        if (face != nullptr)
        {
            FT_Done_Face(face);
        }
        if (library != nullptr)
        {
            FT_Done_FreeType(library);
        }
    }

    void ClipToCell(FT_Glyph_Metrics& m) const
    {
        const FT_Pos top = std::min<FT_Pos>(m.horiBearingY, static_cast<FT_Pos>(metrics.ascent) << 6);
        const FT_Pos bottom = std::max<FT_Pos>(m.horiBearingY - m.height, -(static_cast<FT_Pos>(metrics.descent) << 6));
        m.horiBearingY = top;
        m.height = top - bottom;
    }

    FT_Face Open(Child& c) const
    {
        if (!c.tried)
        {
            c.tried = true;
            if (FT_New_Face(library, c.file.file.c_str(), c.file.index, &c.face) == 0)
            {
                FT_Select_Charmap(c.face, FT_ENCODING_UNICODE);
                if (FT_HAS_COLOR(c.face) && !FT_IS_SCALABLE(c.face) && c.face->num_fixed_sizes > 0)
                {
                    FT_Select_Size(c.face, 0);
                    const double strike = c.face->available_sizes[0].y_ppem / 64.0;
                    c.scale = strike > 0 ? ppem / strike : 1.0;
                }
                else
                    FT_Set_Pixel_Sizes(c.face, 0, ppem);
            }
            else
                c.face = nullptr;
        }
        return c.face;
    }

    Glyph Lookup(wchar_t c) const
    {
        const FT_UInt own = FT_Get_Char_Index(face, c);
        if (own != 0 || c < 32)
            return {face, own};
        auto known = looked.find(c);
        if (known != looked.end())
            return known->second;
        Glyph found{face, 0};
        if (children.empty())
            for (const FontFile& f : LinkedFonts::Get().Children())
                children.push_back(Child{f});
        for (Child& child : children)
            if (FT_Face linked = Open(child))
                if (const FT_UInt index = FT_Get_Char_Index(linked, c))
                {
                    found = {linked, index, child.scale};
                    break;
                }
        FontFile extra;
        if (found.index == 0 && LinkedFonts::Get().Fallback(static_cast<char32_t>(c), extra))
        {
            Child* child = nullptr;
            for (Child& existing : children)
                if (existing.file.file == extra.file && existing.file.index == extra.index)
                    child = &existing;
            if (child == nullptr)
            {
                children.push_back(Child{extra});
                child = &children.back();
            }
            if (FT_Face linked = Open(*child))
                if (const FT_UInt index = FT_Get_Char_Index(linked, c))
                    found = {linked, index, child->scale};
        }
        looked.emplace(c, found);
        return found;
    }

    GlyphLookup Lookups() const
    {
        return [this](wchar_t c) { return Lookup(c); };
    }

    std::vector<Glyph> ShapeLinked(const std::wstring& run) const
    {
        if (run.empty())
            return {};
        const Glyph first = Lookup(run.front());
        if (first.index == 0 || first.scale != 1.0)
            return {};
        for (wchar_t c : run)
        {
            const Glyph g = Lookup(c);
            if (g.index == 0 || g.face != first.face)
                return {};
        }
        hb_font_t*& shaper = shapers[first.face];
        if (shaper == nullptr)
            shaper = hb_ft_font_create_referenced(first.face);
        hb_buffer_t* buffer = hb_buffer_create();
        std::vector<uint32_t> codes(run.begin(), run.end());
        hb_buffer_add_utf32(buffer, codes.data(), static_cast<int>(codes.size()), 0, static_cast<int>(codes.size()));
        hb_buffer_guess_segment_properties(buffer);
        hb_shape(shaper, buffer, nullptr, 0);
        unsigned count = 0;
        const hb_glyph_info_t* info = hb_buffer_get_glyph_infos(buffer, &count);
        std::vector<Glyph> glyphs;
        glyphs.reserve(count);
        for (unsigned i = 0; i < count; i++)
            glyphs.push_back({first.face, info[i].codepoint, first.scale});
        hb_buffer_destroy(buffer);
        return glyphs;
    }

    LinkedShaper Shaper() const
    {
        return [this](const std::wstring& run) { return ShapeLinked(run); };
    }

    static int CellIncrement(const FT_Glyph_Metrics& m)
    {
        return static_cast<int>(((m.horiAdvance + 63) & -64) >> 6);
    }

    int Advance(const Glyph& g) const
    {
        auto known = advances.find({g.face, g.index});
        if (known == advances.end())
        {
            int advance = 0;
            if (g.scale != 1.0)
                advance = FT_Load_Glyph(g.face, g.index, FT_LOAD_COLOR) == 0
                              ? static_cast<int>(g.face->glyph->metrics.horiAdvance / 64.0 * g.scale + 0.5)
                              : 0;
            else if (FT_Load_Glyph(g.face, g.index, LoadMetrics) == 0)
                advance = CellIncrement(g.face->glyph->metrics);
            known = advances.emplace(std::make_pair(g.face, g.index), advance).first;
        }
        return known->second;
    }
    void EnsureAsciiCache() const
    {
        if (asciiReady || face == nullptr)
            return;
        asciiReady = true;
        for (int c = 0; c < 128; c++)
        {
            const FT_UInt idx = FT_Get_Char_Index(face, static_cast<FT_ULong>(c));
            asciiGlyphs[c] = idx;
            asciiAdvances[c] = Advance(Glyph{face, idx});
        }
    }

    int Extent(const std::wstring& text, size_t count) const
    {
        const size_t n = std::min(count, text.size());
        if (n == 0)
            return 0;
        if (!NeedsShaping(text))
        {
            EnsureAsciiCache();
            int width = 0;
            for (size_t i = 0; i < n; i++)
            {
                const wchar_t c = text[i];
                if (c >= 0 && c < 128 && (asciiGlyphs[c] != 0 || c < 32))
                    width += asciiAdvances[c];
                else
                    width += Advance(Lookup(c));
            }
            return width;
        }
        int width = 0;
        for (const Glyph& g : GlyphsToDraw(face, text.substr(0, n), font, Lookups(), Shaper()))
            width += Advance(g);
        return width;
    }

    const CachedLcdGlyph& LoadLcdCached(FT_Face targetFace, FT_UInt glyph) const
    {
        const auto key = std::make_pair(targetFace, glyph);
        auto it = lcdCache.find(key);
        if (it != lcdCache.end())
            return it->second;

        CachedLcdGlyph entry;
        const auto flags = grayscale ? LoadMetrics : LoadLcd;
        if (FT_Load_Glyph(targetFace, glyph, flags) == 0)
        {
            entry.valid = true;
            FT_Glyph_Metrics m = targetFace->glyph->metrics;
            ClipToCell(m);
            FT_Pos xMin = m.horiBearingX & -64;
            const FT_Pos xMax = (m.horiBearingX + m.width + 63) & -64;
            const FT_Pos yMax = (m.horiBearingY + 63) & -64;
            const FT_Pos yMin = (m.horiBearingY - m.height) & -64;
            entry.lcdAdvance = Impl::CellIncrement(m);
            entry.metricAdvance = Advance(Glyph{targetFace, glyph});
            if (targetFace->glyph->format != FT_GLYPH_FORMAT_OUTLINE ||
                FT_Load_Glyph(targetFace, glyph, flags) != 0)
            {
                entry.width = std::max<int>(1, static_cast<int>((xMax - xMin) >> 6));
                entry.height = std::max<int>(1, static_cast<int>((yMax - yMin) >> 6));
                entry.originX = static_cast<int>(xMin >> 6);
                entry.originY = static_cast<int>(yMax >> 6);
            }
            else
            {
                int width = std::max<int>(1, static_cast<int>((xMax - xMin) >> 6));
                const int height = std::max<int>(1, static_cast<int>((yMax - yMin) >> 6));
                int originX = static_cast<int>(xMin >> 6);
                const int originY = static_cast<int>(yMax >> 6);
                if (targetFace->glyph->format == FT_GLYPH_FORMAT_OUTLINE && m.width > 0 && m.height > 0 &&
                    FT_Render_Glyph(targetFace->glyph, grayscale ? FT_RENDER_MODE_NORMAL : FT_RENDER_MODE_LCD) == 0)
                {
                    const int channels = grayscale ? 1 : 3;
                    if (!grayscale)
                    {
                        width += 2;
                        originX -= 1;
                        xMin -= 64;
                    }
                    const FT_Bitmap& bitmap = targetFace->glyph->bitmap;
                    entry.cell.assign(static_cast<size_t>(width) * height, 0);
                    const unsigned char* src = bitmap.buffer;
                    int srcWidth = static_cast<int>(bitmap.width), srcHeight = static_cast<int>(bitmap.rows);
                    int dstX = 0, dstY = 0, w = width, h = height;
                    const int xShift = targetFace->glyph->bitmap_left - static_cast<int>(xMin >> 6);
                    if (xShift < 0)
                    {
                        src += channels * -xShift;
                        srcWidth -= channels * -xShift;
                    }
                    else
                    {
                        dstX = xShift;
                        w -= xShift;
                    }
                    const int yShift = static_cast<int>(yMax >> 6) - targetFace->glyph->bitmap_top;
                    if (yShift < 0)
                    {
                        src += bitmap.pitch * -yShift;
                        srcHeight -= -yShift;
                    }
                    else
                    {
                        dstY = yShift;
                        h -= yShift;
                    }
                    w = std::min(w, srcWidth / channels);
                    h = std::min(h, srcHeight);
                    for (int row = 0; row < h; row++)
                    {
                        for (int col = 0; col < w; col++)
                        {
                            const unsigned char* s = src + row * bitmap.pitch + channels * col;
                            entry.cell[static_cast<size_t>(dstY + row) * width + dstX + col] =
                                grayscale ? s[0] * 0x010101u : (static_cast<unsigned>(s[0]) << 16) | (static_cast<unsigned>(s[1]) << 8) | s[2];
                        }
                    }
                    entry.hasBitmap = true;
                }
                entry.width = width;
                entry.height = height;
                entry.originX = originX;
                entry.originY = originY;
            }
        }
        return lcdCache.emplace(key, std::move(entry)).first->second;
    }
    void DrawLine(QImage& target, int x, int y, const std::wstring& line, const QColor& color, int prefix,
                  bool metricAdvances = false) const;

    int DrawColorGlyph(QImage& target, int pen, int baseline, const Glyph& g) const
    {
        if (FT_Load_Glyph(g.face, g.index, FT_LOAD_COLOR) != 0 || g.face->glyph->bitmap.pixel_mode != FT_PIXEL_MODE_BGRA)
            return 0;
        const FT_Bitmap& bitmap = g.face->glyph->bitmap;
        const int advance = static_cast<int>(g.face->glyph->metrics.horiAdvance / 64.0 * g.scale + 0.5);
        QImage strike(bitmap.buffer, static_cast<int>(bitmap.width), static_cast<int>(bitmap.rows), bitmap.pitch,
                      QImage::Format_ARGB32_Premultiplied);
        const int w = std::max(1, static_cast<int>(bitmap.width * g.scale + 0.5));
        const int h = std::max(1, static_cast<int>(bitmap.rows * g.scale + 0.5));
        const QImage scaled = strike.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const int left = pen + static_cast<int>(g.face->glyph->bitmap_left * g.scale + 0.5);
        const int top = baseline - static_cast<int>(g.face->glyph->bitmap_top * g.scale + 0.5);
        const int cellTop = baseline - metrics.ascent, cellBottom = baseline + metrics.descent;
        for (int row = 0; row < h; row++)
        {
            const int ty = top + row;
            if (ty < std::max(0, cellTop) || ty >= std::min(target.height(), cellBottom))
                continue;
            const QRgb* src = reinterpret_cast<const QRgb*>(scaled.constScanLine(row));
            QRgb* dst = reinterpret_cast<QRgb*>(target.scanLine(ty));
            for (int col = 0; col < w; col++)
            {
                const int tx = left + col;
                if (tx < 0 || tx >= target.width())
                    continue;
                const QRgb p = src[col];
                const int a = qAlpha(p);
                if (a == 0)
                    continue;
                const QRgb b = dst[tx];
                dst[tx] = qRgb(qRed(p) + qRed(b) * (255 - a) / 255, qGreen(p) + qGreen(b) * (255 - a) / 255,
                               qBlue(p) + qBlue(b) * (255 - a) / 255);
            }
        }
        return advance;
    }
};

QtGdiText::QtGdiText(const QtMenuFontSpec& spec)
    : impl_(std::make_unique<Impl>())
{
    Impl& d = *impl_;
    d.grayscale = spec.grayscale;
    d.font.setFamily(QString::fromStdWString(spec.face));
    d.font.setPixelSize(spec.pixelSize);
    d.font.setWeight(static_cast<QFont::Weight>(spec.weight));
    d.font.setItalic(spec.italic);
    d.font.setKerning(false);
    std::string file;
    int index = 0;
    SystemFontsConf();
    if (FcConfig* config = FcInitLoadConfigAndFonts())
    {
        FcPattern* pattern = FcPatternCreate();
        const QByteArray family = QString::fromStdWString(spec.face).toUtf8();
        FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8*>(family.constData()));
        FcPatternAddInteger(pattern, FC_WEIGHT, FcWeightFromOpenType(spec.weight));
        FcPatternAddInteger(pattern, FC_SLANT, spec.italic ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
        FcPatternAddDouble(pattern, FC_PIXEL_SIZE, spec.pixelSize);
        FcConfigSubstitute(config, pattern, FcMatchPattern);
        FcDefaultSubstitute(pattern);
        FcResult result = FcResultNoMatch;
        if (FcPattern* match = FcFontMatch(config, pattern, &result))
        {
            int spacing = 0;
            FcChar8* matched = nullptr;
            if (!spec.fixedPitch && FcPatternGetInteger(match, FC_SPACING, 0, &spacing) == FcResultMatch &&
                spacing >= FC_MONO && FcPatternGetString(match, FC_FAMILY, 0, &matched) == FcResultMatch &&
                FcStrCmpIgnoreCase(matched, reinterpret_cast<const FcChar8*>(family.constData())) != 0 && LinkedFonts::Get().SystemConfig())
            {
                if (auto* fallback = FcFontMatch(LinkedFonts::Get().SystemConfig(), pattern, &result))
                {
                    FcPatternDestroy(match);
                    match = fallback;
                }
            }
            FcChar8* path = nullptr;
            if (FcPatternGetString(match, FC_FILE, 0, &path) == FcResultMatch)
            {
                file = reinterpret_cast<const char*>(path);
            }
            FcPatternGetInteger(match, FC_INDEX, 0, &index);
            if (spec.fixedPitch && FcPatternGetString(match, FC_FAMILY, 0, &matched) == FcResultMatch &&
                QString::fromUtf8(reinterpret_cast<const char*>(matched)).compare(QString::fromStdWString(spec.face), Qt::CaseInsensitive) != 0)
                for (const char* fixed : {"Courier New", "Liberation Mono", "Bitstream Vera Sans Mono"})
                {
                    FcPattern* alternative = FcPatternCreate();
                    FcPatternAddString(alternative, FC_FAMILY, reinterpret_cast<const FcChar8*>(fixed));
                    FcPatternAddInteger(alternative, FC_WEIGHT, FcWeightFromOpenType(spec.weight));
                    FcPatternAddInteger(alternative, FC_SLANT, spec.italic ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
                    FcConfigSubstitute(config, alternative, FcMatchPattern);
                    FcDefaultSubstitute(alternative);
                    FcResult found = FcResultNoMatch;
                    FcPattern* face = FcFontMatch(config, alternative, &found);
                    FcChar8* family = nullptr;
                    FcChar8* facePath = nullptr;
                    const bool exact = face != nullptr && FcPatternGetString(face, FC_FAMILY, 0, &family) == FcResultMatch &&
                                       QString::fromUtf8(reinterpret_cast<const char*>(family)).compare(QLatin1String(fixed), Qt::CaseInsensitive) == 0 &&
                                       FcPatternGetString(face, FC_FILE, 0, &facePath) == FcResultMatch;
                    if (exact)
                    {
                        file = reinterpret_cast<const char*>(facePath);
                        index = 0;
                        FcPatternGetInteger(face, FC_INDEX, 0, &index);
                    }
                    if (face != nullptr)
                        FcPatternDestroy(face);
                    FcPatternDestroy(alternative);
                    if (exact)
                        break;
                }
            FcPatternDestroy(match);
        }
        FcPatternDestroy(pattern);
        FcConfigDestroy(config);
    }
    if (file.empty() || FT_Init_FreeType(&d.library) != 0 || FT_New_Face(d.library, file.c_str(), index, &d.face) != 0)
    {
        return;
    }
    FT_Library_SetLcdFilter(d.library, FT_LCD_FILTER_DEFAULT);
    FT_Select_Charmap(d.face, FT_ENCODING_UNICODE);
    const int ppem = spec.pixelSize;
    d.ppem = ppem;
    FT_Set_Pixel_Sizes(d.face, 0, ppem);

    bool fromVdmx = false;
    FT_ULong length = 0;
    if (FT_Load_Sfnt_Table(d.face, TTAG_VDMX, 0, nullptr, &length) == 0 && length >= 6)
    {
        std::vector<unsigned char> vdmx(length);
        FT_Load_Sfnt_Table(d.face, TTAG_VDMX, 0, vdmx.data(), &length);
        const unsigned numRatios = BigEndian16(&vdmx[4]);
        for (unsigned r = 0; r < numRatios && !fromVdmx; r++)
        {
            const size_t ratio = 6 + 4 * r;
            if (ratio + 4 > length || vdmx[ratio] == 0)
            {
                continue;
            }
            const unsigned x = vdmx[ratio + 1], yStart = vdmx[ratio + 2], yEnd = vdmx[ratio + 3];
            if (!((x == 0 && yStart == 0 && yEnd == 0) || (x == 1 && 1 >= yStart && 1 <= yEnd)))
            {
                continue;
            }
            const size_t groupOffsetAt = 6 + 4 * numRatios + 2 * r;
            if (groupOffsetAt + 2 > length)
            {
                break;
            }
            const size_t group = BigEndian16(&vdmx[groupOffsetAt]);
            if (group + 4 > length)
            {
                break;
            }
            const unsigned records = BigEndian16(&vdmx[group]);
            const unsigned startSize = vdmx[group + 2], endSize = vdmx[group + 3];
            if (ppem < static_cast<int>(startSize) || ppem > static_cast<int>(endSize))
            {
                break;
            }
            for (unsigned i = 0; i < records; i++)
            {
                const size_t rec = group + 4 + 6 * i;
                if (rec + 6 > length)
                {
                    break;
                }
                const int pel = static_cast<int>(BigEndian16(&vdmx[rec]));
                if (pel > ppem)
                {
                    break;
                }
                if (pel == ppem)
                {
                    d.metrics.ascent = static_cast<short>(BigEndian16(&vdmx[rec + 2]));
                    d.metrics.descent = -static_cast<short>(BigEndian16(&vdmx[rec + 4]));
                    fromVdmx = true;
                    break;
                }
            }
            break;
        }
    }
    if (!fromVdmx)
    {
        const auto* os2 = static_cast<TT_OS2*>(FT_Get_Sfnt_Table(d.face, FT_SFNT_OS2));
        const auto* hhea = static_cast<TT_HoriHeader*>(FT_Get_Sfnt_Table(d.face, FT_SFNT_HHEA));
        FT_Long ascent = 0, descent = 0;
        if (os2 != nullptr && os2->usWinAscent + os2->usWinDescent != 0)
        {
            ascent = os2->usWinAscent;
            descent = os2->usWinDescent;
        }
        else if (hhea != nullptr)
        {
            ascent = hhea->Ascender;
            descent = -hhea->Descender;
        }
        const FT_Fixed emScale = FT_MulDiv(ppem, 1 << 16, d.face->units_per_EM);
        d.metrics.ascent = static_cast<int>(FT_MulFix(ascent, emScale));
        d.metrics.descent = static_cast<int>(FT_MulFix(descent, emScale));
    }
    d.metrics.height = d.metrics.ascent + d.metrics.descent;
    d.metrics.internalLeading = d.metrics.height - ppem;
    const auto* os2 = static_cast<TT_OS2*>(FT_Get_Sfnt_Table(d.face, FT_SFNT_OS2));
    if (os2 != nullptr)
        d.metrics.aveCharWidth =
            static_cast<int>((FT_MulFix(os2->xAvgCharWidth, FT_MulDiv(ppem * 64, 1 << 16, d.face->units_per_EM)) + 32) >> 6);
    if (d.metrics.aveCharWidth <= 0)
        d.metrics.aveCharWidth = 1;
}

QtGdiText::~QtGdiText() = default;

bool QtGdiText::IsValid() const
{
    return impl_->face != nullptr;
}

QtGdiTextMetrics QtGdiText::Metrics() const
{
    return impl_->metrics;
}

int QtGdiText::TextWidth(const std::wstring& text) const
{
    if (!IsValid())
    {
        return 0;
    }
    int prefix = -1;
    const std::wstring line = ProcessPrefixes(text, prefix);
    return impl_->Extent(line, line.size());
}

void QtGdiText::Draw(QImage& target, int x, int y, const std::wstring& text, const QColor& color,
                     bool hidePrefix) const
{
    if (!IsValid())
    {
        return;
    }
    int prefix = -1;
    const std::wstring line = ProcessPrefixes(text, prefix);
    impl_->DrawLine(target, x, y, line, color, hidePrefix ? -1 : prefix);
}

int QtGdiText::MissingGlyphs(const std::wstring& text) const
{
    if (!IsValid())
    {
        return 0;
    }
    int missing = 0;
    for (const Glyph& g : GlyphsToDraw(impl_->face, text, impl_->font, impl_->Lookups(), impl_->Shaper()))
    {
        missing += g.index == 0 ? 1 : 0;
    }
    return missing;
}

int QtGdiText::PlainWidth(const std::wstring& text) const
{
    return IsValid() ? impl_->Extent(text, text.size()) : 0;
}

std::wstring QtGdiText::CompactPath(const std::wstring& path, int width) const
{
    return CompactPathText(path, width, [this](const std::wstring& text) { return PlainWidth(text); });
}

std::vector<int> QtGdiText::CumulativeWidths(const std::wstring& text, bool completeExtents) const
{
    std::vector<int> widths;
    if (!IsValid())
    {
        return widths;
    }
    if (!completeExtents && GdiReorders(text))
    {
        return std::vector<int>(text.size(), 0);
    }
    widths.reserve(text.size());
    if (!NeedsShaping(text))
    {
        int width = 0;
        for (const Glyph& g : GlyphsToDraw(impl_->face, text, impl_->font, impl_->Lookups(), impl_->Shaper()))
        {
            width += impl_->Advance(g);
            widths.push_back(width);
        }
        return widths;
    }
    for (size_t i = 1; i <= text.size(); i++)
    {
        widths.push_back(impl_->Extent(text, i));
    }
    return widths;
}

void QtGdiText::DrawPlain(QImage& target, int x, int y, const std::wstring& text, const QColor& color) const
{
    if (IsValid())
    {
        impl_->DrawLine(target, x, y, text, color, -1);
    }
}

void QtGdiText::DrawScript(QImage& target, int x, int y, const std::wstring& text, const QColor& color,
                           const QColor& background) const
{
    if (!IsValid())
    {
        return;
    }
    if (!background.isValid())
    {
        impl_->DrawLine(target, x, y, text, color, -1, true);
        return;
    }
    const std::vector<size_t> starts = ScriptItemStarts(text);
    int pen = x;
    for (size_t i = 0; i < starts.size(); i++)
    {
        const size_t end = i + 1 < starts.size() ? starts[i + 1] : text.size();
        const std::wstring item = text.substr(starts[i], end - starts[i]);
        const int width = impl_->Extent(item, item.size());
        const QRect box = QRect(pen, y, width, impl_->metrics.height).intersected(target.rect());
        if (!box.isEmpty())
        {
            const QRgb fill = background.rgb();
            for (int row = box.top(); row <= box.bottom(); row++)
            {
                QRgb* line = reinterpret_cast<QRgb*>(target.scanLine(row));
                std::fill(line + box.left(), line + box.right() + 1, fill);
            }
        }
        impl_->DrawLine(target, pen, y, item, color, -1, true);
        pen += width;
    }
}

void QtGdiText::Impl::DrawLine(QImage& target, int x, int y, const std::wstring& line, const QColor& color,
                               int prefix, bool metricAdvances) const
{
    const Impl& d = *this;
    const int baseline = y + d.metrics.ascent;
    const int textR = color.red(), textG = color.green(), textB = color.blue();
    auto blend = [this](int dst, int src, int alpha)
    {
        return grayscale ? GrayChannel(dst, src, alpha) : (src * alpha + dst * (255 - alpha) + 127) / 255;
    };
    int pen = x;
    auto drawOne = [&](const Glyph& g) {
        if (g.scale != 1.0)
        {
            pen += d.DrawColorGlyph(target, pen, baseline, g);
            return;
        }
        const CachedLcdGlyph& cached = d.LoadLcdCached(g.face, g.index);
        if (!cached.valid)
            return;
        if (cached.hasBitmap)
        {
            const int left = pen + cached.originX;
            const int top = baseline - cached.originY;
            const int targetH = target.height();
            const int targetW = target.width();
            const int cw = cached.width;
            for (int row = 0; row < cached.height; row++)
            {
                const int ty = top + row;
                if (ty < 0 || ty >= targetH)
                    continue;
                QRgb* dstLine = reinterpret_cast<QRgb*>(target.scanLine(ty));
                const unsigned* srcRow = cached.cell.data() + static_cast<size_t>(row) * cw;
                for (int col = 0; col < cw; col++)
                {
                    const unsigned a = srcRow[col];
                    const int tx = left + col;
                    if (a == 0 || tx < 0 || tx >= targetW)
                        continue;
                    const QRgb p = dstLine[tx];
                    dstLine[tx] = qRgb(blend(qRed(p), textR, (a >> 16) & 0xFF),
                                       blend(qGreen(p), textG, (a >> 8) & 0xFF),
                                       blend(qBlue(p), textB, a & 0xFF));
                }
            }
        }
        pen += metricAdvances ? cached.metricAdvance : cached.lcdAdvance;
    };
    if (!NeedsShaping(line))
    {
        d.EnsureAsciiCache();
        for (wchar_t c : line)
        {
            if (c >= 0 && c < 128 && (d.asciiGlyphs[c] != 0 || c < 32))
                drawOne(Glyph{d.face, d.asciiGlyphs[c]});
            else
                drawOne(d.Lookup(c));
        }
    }
    else
    {
        for (const Glyph& g : GlyphsToDraw(d.face, line, d.font, d.Lookups(), d.Shaper()))
            drawOne(g);
    }
    if (prefix >= 0)
    {
        const int from = x + d.Extent(line, static_cast<size_t>(prefix));
        const int to = x + d.Extent(line, static_cast<size_t>(prefix) + 1) - 1;
        const int uy = baseline + 1;
        if (uy >= 0 && uy < target.height())
        {
            QRgb* row = reinterpret_cast<QRgb*>(target.scanLine(uy));
            for (int ux = std::max(0, from); ux < to && ux < target.width(); ux++)
            {
                row[ux] = qRgb(textR, textG, textB);
            }
        }
    }
}
}
