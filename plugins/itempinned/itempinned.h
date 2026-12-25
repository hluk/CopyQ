// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once


#include "gui/icons.h"
#include "item/itemwidgetwrapper.h"
#include "item/itemsaverwrapper.h"

#include <QPointer>
#include <QVariant>
#include <QWidget>
#include <QColor>

class ItemPinned final : public QWidget, public ItemWidgetWrapper
{
    Q_OBJECT
    Q_PROPERTY(QColor pinnedIndicatorColor READ pinnedIndicatorColor
               WRITE setPinnedIndicatorColor)
    Q_PROPERTY(int pinnedIndicatorWidth READ pinnedIndicatorWidth
               WRITE setPinnedIndicatorWidth)

public:
    explicit ItemPinned(ItemWidget *childItem);

    QColor pinnedIndicatorColor() const { return m_indicatorColor; }
    void setPinnedIndicatorColor(const QColor &color) { m_indicatorColor = color; }

    int pinnedIndicatorWidth() const { return m_indicatorWidth; }
    void setPinnedIndicatorWidth(int width) { m_indicatorWidth = width; }

protected:
    void paintEvent(QPaintEvent *paintEvent) override;

    void updateSize(QSize maximumSize, int idealWidth) override;

private:
    QColor m_indicatorColor;
    int m_indicatorWidth = 6;
};

class ItemPinnedScriptable final : public ItemScriptable
{
    Q_OBJECT
    Q_PROPERTY(QString mimePinned READ getMimePinned CONSTANT)

public slots:
    bool isPinned();

    void pin();
    void unpin();

    void pinData();
    void unpinData();

    QString getMimePinned() const;
};

class ItemPinnedSaver final : public QObject, public ItemSaverWrapper
{
    Q_OBJECT

public:
    ItemPinnedSaver(QAbstractItemModel *model, const ItemSaverPtr &saver);

    QVariantMap copyItem(const QAbstractItemModel &model, const QVariantMap &itemData) override;

    bool canRemoveItems(const QList<QModelIndex> &indexList, QString *error) override;

    bool canDropItem(const QModelIndex &index) override;

    bool canMoveItems(const QList<QModelIndex> &indexList) override;

private:
    void onRowsInserted(const QModelIndex &parent, int start, int end);
    void onRowsRemoved(const QModelIndex &parent, int start, int end);
    void onRowsMoved(const QModelIndex &, int start, int end, const QModelIndex &, int destinationRow);
    void onDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight);

    void moveRow(int from, int to);
    void updateLastPinned(int from, int to);

    QPointer<QAbstractItemModel> m_model;

    // Last pinned row in list (improves performance of updates).
    int m_lastPinned = -1;
};

class ItemPinnedLoader final : public QObject, public ItemLoaderInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID COPYQ_PLUGIN_ITEM_LOADER_ID)
    Q_INTERFACES(ItemLoaderInterface)

public:
    ItemPinnedLoader();
    ~ItemPinnedLoader();

    QString id() const override { return "itempinned"; }
    QString name() const override { return tr("Pinned Items"); }
    QString author() const override { return QString(); }
    QString description() const override {
        return tr(
            "<p>Pin items to lock them in current row and avoid deletion (unless unpinned).</p>"
            "<p>Provides shortcuts and scripting functionality.</p>"
        );
    }
    QVariant icon() const override { return QVariant(IconThumbtack); }

    QStringList formatsToSave() const override;

    ItemWidget *transform(ItemWidget *itemWidget, const QVariantMap &data) override;

    ItemSaverPtr transformSaver(const ItemSaverPtr &saver, QAbstractItemModel *model) override;

    const QObject *signaler() const override { return this; }

    ItemScriptable *scriptableObject() override;

    QVector<Command> commands() const override;

private:
    ItemLoaderPtr m_transformedLoader;
};
