// SPDX-License-Identifier: GPL-3.0-or-later
#include "tests_itemfilecleanup.h"

#include "common/config.h"
#include "common/mimetypes.h"
#include "item/clipboardmodel.h"
#include "item/itemstore.h"
#include "item/itemwidget.h"
#include "item/serialize.h"

#include <QBuffer>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

#include <utility>

namespace {

using Result = ItemFileCleanup::Result;

class TestSaver final : public ItemSaverInterface {
public:
    bool cleanupWhileSaving = false;

    bool saveItems(const QString &name, const QAbstractItemModel &model, QIODevice *file) override
    {
        if (!serializeData(model, file, 0))
            return false;
        if (cleanupWhileSaving)
            cleanDataFiles({name});
        return true;
    }
};

struct Store {
    QTemporaryDir dir;
    const QString root = dir.filePath(QStringLiteral("items"));
    const QVariant oldPath = qApp->property("CopyQ_item_data_path");
    const QString tab = QUuid::createUuid().toString(QUuid::Id128);
    const QString other = tab + QLatin1Char('b');
    const QStringList tabs{tab, other};

    Store() { qApp->setProperty("CopyQ_item_data_path", root); }
    ~Store() { qApp->setProperty("CopyQ_item_data_path", oldPath); }

    QString tabPath() const
    {
        return tabDataFileBasePath()
                + QString::fromLatin1(tab.toUtf8().toBase64()) + QStringLiteral(".dat");
    }

    bool save(const QString &name, const QByteArray &payload) const
    {
        ClipboardModel model;
        model.insertItem({{mimeText, payload}}, 0);
        return saveItems(name, model, std::make_shared<TestSaver>());
    }

    // Writing to a buffer creates an external file without a saved reference.
    QString createFile(const QByteArray &payload) const
    {
        ClipboardModel model;
        model.insertItem({{mimeText, payload}}, 0);
        QBuffer buf;
        QStringList files;
        if (!buf.open(QIODevice::ReadWrite) || !serializeData(model, &buf, 0)
                || !buf.seek(0) || !itemDataFiles(&buf, &files) || files.size() != 1)
            return {};
        return files.constFirst();
    }
};

} // namespace

ItemFileCleanupTests::ItemFileCleanupTests(const TestInterfacePtr &, QObject *parent)
    : QObject(parent)
{
    setProperty("CopyQ_test_id", QStringLiteral("itemfilecleanup"));
}

void ItemFileCleanupTests::keepsReferencesAcrossBatches() const
{
    Store store;
    QVERIFY(store.dir.isValid());
    const auto first = store.createFile("keep");
    const auto second = store.createFile("also keep");
    QVERIFY(store.save(store.tab, "keep"));
    QVERIFY(store.save(store.other, "also keep"));
    const auto unused = store.createFile("unused");
    QVERIFY(QFile::exists(unused));
    QVERIFY(QDir(store.root).mkpath("empty/sub/dir"));

    ItemFileCleanup cleanup(store.tabs, nullptr);
    QCOMPARE(cleanup.run(store.tabs, QDeadlineTimer(0)), Result::Pending);
    QCOMPARE(cleanup.run(store.tabs, QDeadlineTimer::Forever), Result::Finished);
    QVERIFY(QFile::exists(first));
    QVERIFY(QFile::exists(second));
    QVERIFY(!QFile::exists(unused));
    QVERIFY(!QFileInfo(unused).dir().exists());
    QVERIFY(!QDir(store.root).exists("empty"));
    removeItems(store.tab);
    cleanDataFiles(store.tabs);
    QVERIFY(!QFile::exists(first));
    QVERIFY(QFile::exists(second));
}

void ItemFileCleanupTests::invalidatesOnSave() const
{
    Store store;
    QVERIFY(store.dir.isValid());
    QStringList paths;
    for (int i = 0; i < 3; ++i)
        paths << store.createFile(QByteArray::number(i));
    ItemFileCleanup cleanup(store.tabs, nullptr);
    QCOMPARE(cleanup.run(store.tabs, QDeadlineTimer(0)), Result::Pending);
    // Save an existing, still unvisited file. Its modification time does not change.
    const int savedIndex = QFile::exists(paths[0]) ? 0 : 1;
    const auto savedPath = paths.at(savedIndex);
    QVERIFY(QFile::exists(savedPath));
    QVERIFY(store.save(store.tab, QByteArray::number(savedIndex)));
    QCOMPARE(cleanup.run(store.tabs, QDeadlineTimer::Forever), Result::Invalidated);
    QVERIFY(QFile::exists(savedPath));
    cleanDataFiles(store.tabs);
    for (const auto &path : std::as_const(paths))
        QCOMPARE(QFile::exists(path), path == savedPath);
}

void ItemFileCleanupTests::skipsCleanupWhileSaving() const
{
    Store store;
    QVERIFY(store.dir.isValid());
    const QByteArray payload("pending");
    const auto pending = store.createFile(payload);
    const auto unused = store.createFile("unused");
    QVERIFY(QFile::exists(pending));
    QVERIFY(QFile::exists(unused));

    // A plugin may process events after writing data but before the tab is committed.
    ClipboardModel model;
    model.insertItem({{mimeText, payload}}, 0);
    const auto saver = std::make_shared<TestSaver>();
    saver->cleanupWhileSaving = true;
    QVERIFY(saveItems(store.tab, model, saver));
    QVERIFY(QFile::exists(pending));
    QVERIFY(QFile::exists(unused));

    cleanDataFiles(store.tabs);
    QVERIFY(QFile::exists(pending));
    QVERIFY(!QFile::exists(unused));
}

void ItemFileCleanupTests::invalidatesOnMoveAndRemove() const
{
    Store store;
    QVERIFY(store.dir.isValid());
    const auto path = store.createFile("moved");
    QVERIFY(store.save(store.tab, "moved"));
    ItemFileCleanup beforeMove(store.tabs, nullptr);
    QVERIFY(moveItems(store.tab, store.other));
    QCOMPARE(beforeMove.run(store.tabs, QDeadlineTimer::Forever), Result::Invalidated);
    ItemFileCleanup beforeRemove(store.tabs, nullptr);
    removeItems(store.other);
    QCOMPARE(beforeRemove.run(store.tabs, QDeadlineTimer::Forever), Result::Invalidated);
    QVERIFY(QFile::exists(path));
    cleanDataFiles(store.tabs);
    QVERIFY(!QFile::exists(path));
}

void ItemFileCleanupTests::changedTabsAndRootStopCleanup() const
{
    Store store;
    QVERIFY(store.dir.isValid());
    const auto path = store.createFile("spare");
    ItemFileCleanup tabsChanged(store.tabs, nullptr);
    QCOMPARE(tabsChanged.run({store.tab}, QDeadlineTimer::Forever), Result::Invalidated);
    ItemFileCleanup rootChanged(store.tabs, nullptr);
    qApp->setProperty("CopyQ_item_data_path", QString());
    QCOMPARE(rootChanged.run(store.tabs, QDeadlineTimer::Forever), Result::Invalidated);
    QVERIFY(QFile::exists(path));
}

void ItemFileCleanupTests::unreadableIndexStopsCleanup() const
{
    Store store;
    QVERIFY(store.dir.isValid());
    const auto path = store.createFile("still needed");
    QVERIFY(store.save(store.tab, "still needed"));
    const auto name = store.tabPath();
    QVERIFY(QFile::exists(name));
    QVERIFY(QFile::resize(name, 1));
    QTest::ignoreMessage(QtCriticalMsg, "Corrupted data: Failed to read length");
    cleanDataFiles(store.tabs);
    QVERIFY(QFile::exists(path));
}

void ItemFileCleanupTests::invalidItemHeaderStopsCleanup() const
{
    Store store;
    QVERIFY(store.dir.isValid());
    const auto path = store.createFile("keep on error");
    for (const qint32 version : {-2, -3, -4}) {
        QFile index(store.tabPath());
        QVERIFY(index.open(QIODevice::WriteOnly));
        QDataStream out(&index);
        out.setVersion(QDataStream::Qt_4_7);
        out << qint32(1) << version << qint32(-1);
        if (version == -3)
            out << QByteArray("invalid");
        QCOMPARE(out.status(), QDataStream::Ok);
        index.close();
        cleanDataFiles(store.tabs);
        QVERIFY(QFile::exists(path));
    }
}
