// SPDX-License-Identifier: GPL-3.0-or-later
#include "tests_clipboarddata.h"

#include "common/common.h"
#include "common/contenttype.h"
#include "common/mimetypes.h"
#include "item/clipboardmodel.h"
#include "item/serialize.h"

#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QMimeData>
#include <QMovie>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <utility>

namespace {

struct ImageSource {
    QByteArray bytes;
    int *reads;

    QByteArray read() const
    {
        ++*reads;
        return bytes;
    }
};

QByteArray imageBytes(const char *format, Qt::GlobalColor color)
{
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(color);
    QBuffer buffer;
    if ( !image.save(&buffer, format) )
        return {};
    return buffer.data();
}

} // namespace

Q_DECLARE_METATYPE(ImageSource)

ClipboardDataTests::ClipboardDataTests(const TestInterfacePtr &, QObject *parent)
    : QObject(parent)
{
    setProperty("CopyQ_test_id", QStringLiteral("clipboarddata"));
}

void ClipboardDataTests::initTestCase() const
{
    registerDataFileConverter();
    QMetaType::registerConverter(&ImageSource::read);
}

void ClipboardDataTests::imageReadOnce() const
{
    const auto png = imageBytes("png", Qt::red);
    const auto bmp = imageBytes("bmp", Qt::blue);
    QVERIFY(!png.isEmpty());
    QVERIFY(!bmp.isEmpty());
    int pngReads = 0;
    int bmpReads = 0;
    const QVariantMap data{
        {"image/bmp", QVariant::fromValue(ImageSource{bmp, &bmpReads})},
        {"image/png", QVariant::fromValue(ImageSource{png, &pngReads})},
        {mimeClipboardMode, QByteArray("clipboard")},
        {mimeText, QByteArray("caption")}
    };
    const std::unique_ptr<QMimeData> mime(createMimeData(data));
    QCOMPARE(pngReads, 1);
    QCOMPARE(bmpReads, 1);
    QCOMPARE(mime->data("image/png"), png);
    QCOMPARE(mime->data("image/bmp"), bmp);
    QCOMPARE(mime->text(), QStringLiteral("caption"));
    QVERIFY(!mime->hasFormat(mimeClipboardMode));
    QCOMPARE(mime->formats().first(), QStringLiteral("application/x-qt-image"));
    QCOMPARE(mime->imageData().value<QImage>().pixelColor(0, 0), QColor(Qt::red));
}

void ClipboardDataTests::imageFormatFallback() const
{
    const auto bmp = imageBytes("bmp", Qt::blue);
    QVERIFY(!bmp.isEmpty());
    int reads = 0;
    const QVariantMap data{
        {"image/png", QVariant::fromValue(ImageSource{"broken", &reads})},
        {"image/bmp", bmp}
    };
    const std::unique_ptr<QMimeData> mime(createMimeData(data));
    QCOMPARE(reads, 1);
    QCOMPARE(mime->data("image/png"), QByteArray("broken"));
    QCOMPARE(mime->imageData().value<QImage>().pixelColor(0, 0), QColor(Qt::blue));
}

void ClipboardDataTests::animatedImageIsPreserved() const
{
    if ( !QMovie::supportedFormats().contains("gif") )
        QSKIP("GIF reader is not installed");

    auto gif = QByteArray::fromHex(
        "47494638396101000100800000000000ffffff"
        "21f904000a0000002c0000000001000100000202440100"
        "21f904000a0000002c00000000010001000002024c0100"
        "3b");
    QBuffer buffer(&gif);
    QVERIFY(buffer.open(QIODevice::ReadOnly));
    const QMovie movie(&buffer, "gif");
    QCOMPARE(movie.frameCount(), 2);
    int reads = 0;
    const QVariantMap data{{"image/gif", QVariant::fromValue(ImageSource{gif, &reads})}};
    const std::unique_ptr<QMimeData> mime(createMimeData(data));
    QCOMPARE(reads, 1);
    QCOMPARE(mime->data("image/gif"), gif);
    QVERIFY(!mime->hasImage());
}

void ClipboardDataTests::externalDataRoundTrip() const
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto savedPath = qApp->property("CopyQ_item_data_path");
    const auto restorePath = qScopeGuard([&savedPath] { qApp->setProperty("CopyQ_item_data_path", savedPath); });
    qApp->setProperty("CopyQ_item_data_path", dir.path());

    const QByteArray payload("file contents");
    const QVariantMap large{{mimeText, payload}};
    const QVariantMap smallItem{{mimeText, QByteArray("text")}};
    ClipboardModel original;
    original.insertItem(smallItem, 0);
    original.insertItem(large, 1);
    QBuffer tab;
    QVERIFY(tab.open(QIODevice::ReadWrite));
    QVERIFY(serializeData(original, &tab, 4));
    QVERIFY(tab.seek(0));
    ClipboardModel loaded;
    QVERIFY(deserializeData(&loaded, &tab));
    QVERIFY(loaded.moveRows({}, 1, 1, {}, 0));

    for (const auto &[threshold, expected] : {
            std::pair{4, 1}, std::pair{0, 2}, std::pair{4, 1},
            std::pair{int(payload.size()), 0}, std::pair{-1, 0}, std::pair{4, 1}}) {
        QBuffer result;
        QVERIFY(result.open(QIODevice::ReadWrite));
        QVERIFY(serializeData(loaded, &result, threshold));
        QVERIFY(result.seek(0));
        QStringList files;
        QVERIFY(itemDataFiles(&result, &files));
        QCOMPARE(files.size(), expected);
        QVERIFY(result.seek(0));
        ClipboardModel restored;
        QVERIFY(deserializeData(&restored, &result));
        QCOMPARE(restored.rowCount(), 2);
        QCOMPARE(restored.index(0, 0).data(contentType::data).toMap().value(mimeText).toByteArray(), payload);
        QCOMPARE(restored.index(1, 0).data(contentType::data).toMap().value(mimeText).toByteArray(), QByteArray("text"));
    }
}

void ClipboardDataTests::keepVerifiedFileReference() const
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto savedPath = qApp->property("CopyQ_item_data_path");
    const auto restorePath = qScopeGuard([&savedPath] { qApp->setProperty("CopyQ_item_data_path", savedPath); });
    qApp->setProperty("CopyQ_item_data_path", dir.path());

    ClipboardModel original;
    original.insertItem({{mimeText, QByteArray("file contents")}}, 0);
    QBuffer tab;
    QVERIFY(tab.open(QIODevice::ReadWrite));
    QVERIFY(serializeData(original, &tab, 4));
    QVERIFY(tab.seek(0));
    QStringList files;
    QVERIFY(itemDataFiles(&tab, &files));
    QCOMPARE(files.size(), 1);
    QVERIFY(tab.seek(0));
    ClipboardModel loaded;
    QVERIFY(deserializeData(&loaded, &tab));

    QBuffer verified;
    QVERIFY(verified.open(QIODevice::WriteOnly));
    QVERIFY(serializeData(loaded, &verified, 4));
    QCOMPARE(verified.data(), tab.data());

    // A second save should reuse the verified reference without querying the file.
    const auto path = files.first();
    const auto moved = path + ".hold";
    QVERIFY(QFile::rename(path, moved));
    QBuffer secondSave;
    QVERIFY(secondSave.open(QIODevice::WriteOnly));
    QVERIFY(serializeData(loaded, &secondSave, 4));
    QVERIFY(QFile::rename(moved, path));
    QCOMPARE(secondSave.data(), verified.data());
}
