// SPDX-License-Identifier: GPL-3.0-or-later

#include "textdata.h"

#include "common/mimetypes.h"

#include <QLocale>
#include <QString>
#include <QVariantMap>

#include <algorithm>
#include <iterator>

namespace {

const QLatin1String mimePluginPrefix(COPYQ_MIME_PREFIX "item");

QString escapeHtmlSpaces(const QString &str)
{
    return QString(str)
            .replace(' ', QLatin1String("&nbsp;"))
            .replace('\n', QLatin1String("<br />"));
}

bool isPluginFormat(const QString &mime)
{
    return mime.startsWith(mimePrivatePrefix) || (
        mime.startsWith(mimePluginPrefix)
        && mime.size() > mimePluginPrefix.size()
    );
}

} // namespace

uint hash(const QVariantMap &data)
{
    uint seed = 0;
#if QT_VERSION >= QT_VERSION_CHECK(6,10,0)
    QtPrivate::QHashCombine hash(seed);
#else
    QtPrivate::QHashCombine hash;
#endif

    for (auto it = data.constBegin(); it != data.constEnd(); ++it) {
        const auto &mime = it.key();

        // Skip some special data.
        if (mime == mimeWindowTitle || mime == mimeOwner || mime == mimeClipboardMode)
            continue;

        if ( isPluginFormat(mime) )
            continue;

        seed = hash(seed, mime);

        const auto &value = it.value();
        if ( value.typeId() == QMetaType::QByteArray )
            seed = hash(seed, value.toByteArray());
        else
            seed = hash(seed, value.toString());
    }

    return seed;
}

QString quoteString(const QString &str)
{
    return QLocale().quoteString(str);
}

QString escapeHtml(const QString &str)
{
    return escapeHtmlSpaces(str.toHtmlEscaped());
}

QString getTextData(const QByteArray &bytes)
{
    // QString::fromUtf8(bytes) ends string at first '\0'.
    return QString::fromUtf8( bytes.constData(), bytes.size() );
}

QString getTextData(const QVariantMap &data, const QString &mime)
{
    if (mime.isEmpty())
        return getTextData(data);

    const auto it = data.find(mime);
    if ( it != data.constEnd() )
        return getTextData( it->toByteArray() );

    return QString();
}

QString getTextData(const QVariantMap &data)
{
    for (const auto &mime : {mimeTextUtf8, mimeText, mimeUriList}) {
        const auto it = data.find(mime);
        if ( it != data.constEnd() )
            return getTextData( it->toByteArray() );
    }

    return QString();
}

void setTextData(QVariantMap *data, const QString &text, const QString &mime)
{
    data->insert(mime, text.toUtf8());
}

void setTextData(QVariantMap *data, const QString &text)
{
    setTextData(data, text, mimeText);
    data->remove(mimeTextUtf8);
}

QVariantMap createDataMap(const QString &format, const QVariant &value)
{
    QVariantMap dataMap;
    dataMap.insert(format, value);
    return dataMap;
}

QVariantMap createDataMap(const QString &format, const QByteArray &value)
{
    return createDataMap( format, QVariant(value) );
}

QVariantMap createDataMap(const QString &format, const QString &value)
{
    return createDataMap( format, value.toUtf8() );
}

QString accentsRemoved(const QString &text)
{
    // Characters before U+00C0 have no accent to remove.
    const bool canHaveAccents = std::any_of(
        std::begin(text), std::end(text),
        [](QChar c){ return c.unicode() >= 0xC0; });
    if (!canHaveAccents)
        return text;

    QString result = text.normalized(QString::NormalizationForm_D);
    const auto newEnd = std::remove_if(
        std::begin(result), std::end(result),
        [](QChar c){ return c.category() == QChar::Mark_NonSpacing; });
    const auto newSize = std::distance(std::begin(result), newEnd);
    result.resize(newSize);
    return result;
}
