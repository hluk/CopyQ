// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDeadlineTimer>
#include <QSet>
#include <QStringList>
#include <memory>

class ItemFactory;
class ItemSaverInterface;
class QAbstractItemModel;
class QDirIterator;
using ItemSaverPtr = std::shared_ptr<ItemSaverInterface>;

namespace Encryption {
    class EncryptionKey;
}

/** Load items from configuration file. */
ItemSaverPtr loadItems(const QString &tabName, QAbstractItemModel &model //!< Model for items.
        , ItemFactory *itemFactory, int maxItems);

/** Save items to configuration file. */
bool saveItems(const QString &tabName, const QAbstractItemModel &model //!< Model containing items to save.
        , const ItemSaverPtr &saver);

/** Remove configuration file for items. */
void removeItems(const QString &tabName //!< See ClipboardBrowser::getID().
        );

/** Move configuration file for items. */
bool moveItems(
        const QString &oldId, //!< See ClipboardBrowser::getID().
        const QString &newId //!< See ClipboardBrowser::getID().
        );

/** Scan the data store in bounded batches on the server thread. */
class ItemFileCleanup final {
public:
    ItemFileCleanup(const QStringList &tabNames, const Encryption::EncryptionKey *encryptionKey);
    ~ItemFileCleanup();

    enum class Result { Pending, Finished, Invalidated };
    Result run(const QStringList &tabNames, QDeadlineTimer deadline);

private:
    const QStringList m_tabs;
    const QString m_root;
    const quint64 m_revision;
    QSet<QString> m_referenced;
    std::unique_ptr<QDirIterator> m_dirs;
};

void cleanDataFiles(const QStringList &tabNames, const Encryption::EncryptionKey *encryptionKey = nullptr);

void migrateDataFiles();
