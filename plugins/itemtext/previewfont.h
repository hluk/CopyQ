// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTextDocument>

#ifdef Q_OS_WIN
#include <QFontDatabase>
#include <QGuiApplication>
#include <QRawFont>
#include <QTextBlock>
#include <QTextFragment>
#include <QTextLayout>
#include <qt_windows.h>

namespace PreviewFont {

inline int CALLBACK foundFamily(const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM result)
{
    *reinterpret_cast<bool *>(result) = true;
    return 0;
}

// Qt may not know a localized family alias until it has loaded the font.
// Leave those requests to Qt instead of skipping a possible first choice.
inline bool mayBeAlias(const QString &name)
{
    if (name.isEmpty() || name.size() >= LF_FACESIZE || name.contains(QChar::Null)
            || !QFont::substitutes(name).isEmpty())
        return true;

    LOGFONTW font{};
    font.lfCharSet = DEFAULT_CHARSET;
    name.toWCharArray(font.lfFaceName);
    const HDC dc = GetDC(nullptr);
    if (!dc)
        return true;
    bool found = false;
    EnumFontFamiliesExW(dc, &font, foundFamily, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return found;
}

struct FontMatch {
    QString family;
    bool platformDefault = false;
};

inline FontMatch firstFamily(const QFont &font)
{
    const auto names = font.families();
    for (const auto &name : names) {
        if (QFontDatabase::hasFamily(name))
            return names.size() > 1 ? FontMatch{name} : FontMatch{};
        if (mayBeAlias(name))
            return {};
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // QWindowsFontDatabaseBase::familyForStyleHint(AnyStyle) uses Tahoma.
    // QFont::defaultFamily() also builds the entire system fallback list.
    // Application fallbacks take priority, and can vary by script.
    const auto fallback = QStringLiteral("Tahoma");
    if (!names.isEmpty() && font.styleHint() == QFont::AnyStyle
            && QGuiApplication::platformName() == QLatin1String("windows")
            && QFontDatabase::applicationFallbackFontFamilies(QChar::Script_Common).isEmpty()
            && QFont::substitutes(fallback).isEmpty() && QFontDatabase::hasFamily(fallback))
        return {fallback, true};
#endif
    return {};
}

inline bool coversText(const QRawFont &raw, const QTextFragment &fragment, bool platformDefault)
{
    if (!raw.isValid())
        return false;
    const auto text = fragment.text();
    for (const auto c : text) {
        // Only assume the common/Latin platform fallback for ASCII.
        if ((platformDefault && c.unicode() > 0x7f)
                || c.isSurrogate() || c.isMark() || c.category() == QChar::Other_Format
                || !raw.supportsCharacter(c))
            return false;
    }
    return true;
}

// Explicit CSS font lists can make Qt enumerate every installed font even
// when the first available face covers the entire run. Override layout only
// so copying a selection still includes the original document formatting.
inline void apply(QTextDocument *document)
{
    // Syntax-highlighted HTML often repeats the same font across many
    // adjacent colors. Reuse the last lookup only for this layout pass.
    const auto defaultFont = document->defaultFont();
    QFont lastFont;
    QRawFont raw;
    FontMatch match;
    bool haveFont = false;
    for (auto block = document->begin(); block.isValid(); block = block.next()) {
        QList<QTextLayout::FormatRange> ranges;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto source = fragment.charFormat();
            if (!source.hasProperty(QTextFormat::FontFamilies)
                    || source.objectType() != QTextFormat::NoObject)
                continue;
            auto font = source.font().resolve(defaultFont);
            if (!haveFont || font != lastFont) {
                haveFont = true;
                lastFont = font;
                match = firstFamily(font);
                if (!match.family.isEmpty()) {
                    font.setFamilies({match.family});
                    raw = QRawFont::fromFont(font);
                }
            }
            if (match.family.isEmpty() || !coversText(raw, fragment, match.platformDefault))
                continue;
            QTextCharFormat format;
            format.setFontFamilies({match.family});
            const auto start = fragment.position() - block.position();
            if (!ranges.isEmpty() && ranges.constLast().start + ranges.constLast().length == start
                    && ranges.constLast().format == format)
                ranges.last().length += fragment.length();
            else
                ranges.append({start, fragment.length(), format});
        }
        if (!ranges.isEmpty())
            block.layout()->setFormats(ranges);
    }
}

} // namespace PreviewFont
#endif
