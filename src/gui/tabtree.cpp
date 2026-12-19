// SPDX-License-Identifier: GPL-3.0-or-later

#include "tabtree.h"

#include "common/common.h"
#include "common/display.h"
#include "common/timer.h"
#include "gui/geometry.h"
#include "gui/iconfactory.h"
#include "gui/iconfont.h"
#include "gui/tabicons.h"

#include <QApplication>
#include <QLabel>
#include <QList>
#include <QMainWindow>
#include <QMimeData>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QScrollBar>
#include <QStyle>
#include <QHBoxLayout>
#include <QToolBar>
#include <QTreeWidgetItemIterator>

namespace {

enum {
    DataText = Qt::UserRole,
    DataItemCount
};

constexpr int resizeHandleWidth = 8;
constexpr int minimumTabTreeWidth = 32;
constexpr auto widthCapStateOption = "Options/MainWindow_tab_tree_width_cap";

void updateItemSize(QTreeWidgetItem *item)
{
    QSize size(0, 0);

    QWidget *w = item->treeWidget()->itemWidget(item, 0);

    if (w) {
        size = w->minimumSizeHint();

        const auto tree = qobject_cast<TabTree*>(item->treeWidget());
        const QVariant fullSizeHint = w->property("_copyqFullSizeHint");
        if (tree && tree->widthCap() > 0 && fullSizeHint.isValid())
            size = fullSizeHint.toSize();

        if (!item->icon(0).isNull()) {
            const QSize iconSize = item->treeWidget()->iconSize();
            size = QSize(
                        size.width() + iconSize.width() + 8,
                        qMax(size.height(), iconSize.height())
                        );
        }
    }

    item->setSizeHint(0, size);
}

void setItemWidgetSelected(QTreeWidgetItem *item)
{
    if (item == nullptr)
        return;

    QTreeWidget *parent = item->treeWidget();
    if (parent == nullptr)
        return;

    QWidget *w = parent->itemWidget(item, 0);

    if (w) {
        QStyle *style = w->style();
        style->unpolish(w);
        style->polish(w);

        bool selected = parent->currentItem() == item;

        for (auto child : w->findChildren<QWidget *>()) {
            child->setProperty("CopyQ_selected", selected);
            style->unpolish(child);
            style->polish(child);
        }
    }

    updateItemSize(item);
}

QTreeWidgetItem *findLastTreeItem(const QTreeWidget &tree, QStringList *pathComponents)
{
    QTreeWidgetItem *parentItem = nullptr;

    if ( !pathComponents->isEmpty() ) {
        const QString &text = pathComponents->first();

        for (int i = 0; i < tree.topLevelItemCount(); ++i) {
            if ( tree.topLevelItem(i)->data(0, DataText).toString() == text ) {
                parentItem = tree.topLevelItem(i);
                break;
            }
        }
    }

    if (parentItem != nullptr) {
        pathComponents->pop_front();

        while ( !pathComponents->isEmpty() ) {
            const QString &text = pathComponents->first();
            QTreeWidgetItem *item = nullptr;

            for (int i = 0; i < parentItem->childCount(); ++i) {
                if ( parentItem->child(i)->data(0, DataText).toString() == text ) {
                    item = parentItem->child(i);
                    break;
                }
            }

            if (item == nullptr)
                break;

            parentItem = item;
            pathComponents->pop_front();
        }
    }

    return parentItem;
}

QTreeWidgetItem *dropItemsTarget(const QDropEvent &event, const QTreeWidget &parent)
{
    return canDropToTab(event) ? parent.itemAt( event.position().toPoint() ) : nullptr;
}

int itemLabelPadding()
{
    return iconFontSizePixels() / 4;
}

QLabel *createLabel(const QString &objectName, QWidget *parent)
{
    auto *label = new QLabel(parent);
    const int p = itemLabelPadding();
    label->setContentsMargins({p,p,p,p});
    label->setObjectName(objectName);

    return label;
}

class ItemLabel final : public QWidget {
public:
    explicit ItemLabel(QTreeWidgetItem *item)
        : QWidget(item->treeWidget())
        , m_treeWidget(item->treeWidget())
        , m_label(createLabel("tab_tree_item", this))
        , m_labelItemCount(nullptr)
        , m_layout(new QHBoxLayout(this))
    {
        m_label->setBuddy(m_treeWidget);
        m_label->installEventFilter(this);

        m_layout->addWidget(m_label);
        m_layout->setContentsMargins({});
        m_layout->addStretch(1);
        m_layout->setSizeConstraint(QLayout::SetMinimumSize);

        updateFromItem(item);
    }

    void updateFromItem(QTreeWidgetItem *item)
    {
        const QString text = item->data(0, DataText).toString();
        const QString itemCount = item->data(0, DataItemCount).toString();
        setItemCountLabel(itemCount);
        setText(text);
    }

    void setText(const QString &text)
    {
        m_text = text;
        m_label->setText(text);
        setProperty( "_copyqFullSizeHint", QWidget::minimumSizeHint() );
        updateText();
    }

    void updateText()
    {
        QString text = m_text;
        QString toolTip;

        const auto tree = qobject_cast<TabTree*>(m_treeWidget);
        if (tree && tree->widthCap() > 0) {
            const QPoint labelPosition = m_label->mapToGlobal(QPoint(0, 0))
                - m_treeWidget->viewport()->mapToGlobal(QPoint(0, 0));
            int width = m_treeWidget->viewport()->width() - labelPosition.x();
            const QMargins margins = m_label->contentsMargins();
            width -= margins.left() + margins.right();
            if (m_labelItemCount) {
                const int spacing = m_layout->spacing() >= 0
                    ? m_layout->spacing()
                    : style()->pixelMetric(QStyle::PM_LayoutHorizontalSpacing);
                width -= m_labelItemCount->sizeHint().width() + spacing;
            }

            if (width > 0) {
                const QString elidedText = m_label->fontMetrics().elidedText(
                    m_text, Qt::ElideMiddle, width);
                if (elidedText != m_text) {
                    text = elidedText;
                    toolTip = m_text;
                }
            }
        }

        if (m_label->text() != text)
            m_label->setText(text);

        setToolTip(toolTip);
        m_label->setToolTip(toolTip);
    }

    void setItemCountLabel(const QString &itemCount)
    {
        if (itemCount.isEmpty()) {
            delete m_labelItemCount;
            m_labelItemCount = nullptr;
        } else {
            if (!m_labelItemCount) {
                m_labelItemCount = createLabel("tab_item_counter", this);
                setDefaultTabItemCounterStyle(m_labelItemCount);
                m_layout->insertWidget(1, m_labelItemCount);
                m_labelItemCount->show();
            }

            m_labelItemCount->setProperty("text", itemCount);
        }
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == m_label && event->type() == QEvent::Resize)
            updateText();

        if ( event->type() == QEvent::Shortcut ) {
            for ( QTreeWidgetItemIterator it(m_treeWidget->topLevelItem(0)); *it; ++it ) {
                auto item = *it;
                if ( m_treeWidget->itemWidget(item, 0) == this ) {
                    m_treeWidget->setCurrentItem(item);
                    return true;
                }
            }
        }

        return false;
    }

private:
    QTreeWidget *m_treeWidget;
    QLabel *m_label;
    QLabel *m_labelItemCount;
    QHBoxLayout *m_layout;
    QString m_text;
};

ItemLabel *itemLabel(QTreeWidgetItem *item)
{
    return static_cast<ItemLabel*>( item->treeWidget()->itemWidget(item, 0) );
}

void updateItemLabels(QTreeWidget *tree)
{
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        if (auto label = itemLabel(*it))
            label->updateText();
    }
}

void labelItem(QTreeWidgetItem *item)
{
    ItemLabel *label = itemLabel(item);
    if (label) {
        label->updateFromItem(item);
        return;
    }

    QTreeWidget *parent = item->treeWidget();
    label = new ItemLabel(item);
    label->installEventFilter(parent);
    item->setTextAlignment(0, Qt::AlignLeft);
    parent->setItemWidget(item, 0, label);

    setItemWidgetSelected(item);
}

bool isInside(QWidget *child, QWidget *parent)
{
    const QPoint scrollBarPosition = child->mapTo(parent, QPoint(0,0));
    return parent->contentsRect().contains(scrollBarPosition);
}

} // namespace

class TabTreeResizeHandle final : public QWidget
{
public:
    explicit TabTreeResizeHandle(TabTree *tree)
        : QWidget(tree)
        , m_tree(tree)
    {
        setObjectName(QStringLiteral("tab_tree_resize_handle"));
        setFixedWidth(resizeHandleWidth);
        setCursor(Qt::SplitHCursor);
        hide();
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(event);
            return;
        }

        m_dragging = true;
        m_dragStartWidth = m_tree->width();
        m_dragStartX = event->globalPosition().x();
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!m_dragging) {
            QWidget::mouseMoveEvent(event);
            return;
        }

        m_tree->updateResize(
            m_dragStartWidth, event->globalPosition().x() - m_dragStartX);
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (!m_dragging || event->button() != Qt::LeftButton) {
            QWidget::mouseReleaseEvent(event);
            return;
        }

        m_dragging = false;
        m_tree->endResize();
        event->accept();
    }

private:
    TabTree *m_tree;
    int m_dragStartWidth = 0;
    qreal m_dragStartX = 0;
    bool m_dragging = false;
};

TabTree::TabTree(QWidget *parent)
    : QTreeWidget(parent)
{
    m_resizeHandle = new TabTreeResizeHandle(this);

    connect( this, &QTreeWidget::currentItemChanged,
             this, &TabTree::onCurrentItemChanged );

    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::InternalMove);
    setDragDropOverwriteMode(false);
    setDefaultDropAction(Qt::CopyAction); // otherwise tab is lost if moved outside tree

    setFrameShape(QFrame::NoFrame);
    setHeaderHidden(true);
    setSelectionMode(QAbstractItemView::SingleSelection);

    const int x = smallIconSize();
    setIconSize(QSize(x, x));

    setRootIsDecorated(false);

    setMinimumHeight(fontMetrics().lineSpacing() * 3);
    verticalScrollBar()->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);

    verticalScrollBar()->installEventFilter(this);
    m_widthCap = qMax(0, geometryOptionValue(QString::fromLatin1(widthCapStateOption)).toInt());

    connect( this, &QTreeWidget::itemCollapsed, this, &TabTree::updateSize );
    connect( this, &QTreeWidget::itemExpanded, this, &TabTree::updateSize );

    initSingleShotTimer( &m_timerUpdate, 0, this, &TabTree::doUpdateSize );
}

QString TabTree::getCurrentTabPath() const
{
    return getTabPath( currentItem() );
}

bool TabTree::isTabGroup(const QString &tab) const
{
    return isTabGroup( findTreeItem(tab) );
}

QString TabTree::tabName(int tabIndex) const
{
    return getTabPath( findTreeItem(tabIndex) );
}

void TabTree::setTabName(int tabIndex, const QString &tabName)
{
    QTreeWidgetItem *oldItem = findTreeItem(tabIndex);
    Q_ASSERT(oldItem);

    if (getTabPath(oldItem) == tabName)
        return;

    const QString itemCount = oldItem->data(0, DataItemCount).toString();
    insertTab(tabIndex, tabName);
    if (oldItem == currentItem())
        setCurrentTab(tabIndex);

    // Remove old item if it's an empty group.
    m_tabs.removeOne(oldItem);
    if ( isEmptyTabGroup(oldItem) ) {
        deleteItem(oldItem);
    } else {
        // Remove item counter from non-tab group.
        setTabItemCount(oldItem, QString());
    }

    QTreeWidgetItem *newItem = findTreeItem(tabIndex);
    Q_ASSERT(newItem);
    Q_ASSERT(getTabPath(newItem) == tabName);

    if ( !itemCount.isEmpty() )
        setTabItemCount(newItem, itemCount);

    updateItemSize(newItem);
    updateSize();
}

void TabTree::setTabItemCount(const QString &tabName, const QString &itemCount)
{
    QTreeWidgetItem *item = findTreeItem(tabName);
    if (item)
        setTabItemCount(item, itemCount);
}

void TabTree::setTabItemCount(QTreeWidgetItem *item, const QString &itemCount)
{
    item->setData(0, DataItemCount, itemCount);

    ItemLabel *label = itemLabel(item);
    Q_ASSERT(label);
    label->updateFromItem(item);

    updateItemSize(item);
    updateSize();
}

void TabTree::setTabIcon(QTreeWidgetItem *item, const QString &icon)
{
    item->setIcon(0, icon.isEmpty() ? QIcon() : iconFromFile(icon));
    updateItemSize(item);
    updateSize();
}

void TabTree::setTabIcon(const QString &tabName, const QString &icon)
{
    QTreeWidgetItem *item = findTreeItem(tabName);
    if (item)
        setTabIcon(item, icon);
}

void TabTree::insertTab(int index, const QString &path)
{
    QStringList pathComponents = path.split('/');
    QTreeWidgetItem *item = findLastTreeItem(*this, &pathComponents);
    const bool selectTab = topLevelItemCount() == 0;

    for (const auto &text : pathComponents) {
        QTreeWidgetItem *parent = item;

        if (parent != nullptr) {
            int to = 0;
            for ( ; to < parent->childCount(); ++to ) {
                 const int index2 = getTabIndex(parent->child(to));
                 if (index2 != -1 && index < index2)
                     break;
            }
            int from = parent->childCount();
            item = new QTreeWidgetItem(parent);
            if (from != to)
                parent->insertChild(to, parent->takeChild(from));
        } else {
            int to = 0;
            for ( ; to < topLevelItemCount(); ++to ) {
                 const int index2 = getTabIndex(topLevelItem(to));
                 if (index2 != -1 && index < index2)
                     break;
            }
            int from = topLevelItemCount();
            item = new QTreeWidgetItem(this);
            if (from != to)
                insertTopLevelItem(to, takeTopLevelItem(from));
        }

        item->setExpanded(true);
        item->setData(0, DataText, text);

        labelItem(item);
    }

    Q_ASSERT(item != nullptr);
    m_tabs.insert(index, item);

    if (selectTab)
        setCurrentItem(item);

    updateSize();
}

void TabTree::removeTab(int index)
{
    QTreeWidgetItem *item = findTreeItem(index);
    if (item == nullptr)
        return;

    m_tabs.removeOne(item);
    if (item->childCount() == 0)
        deleteItem(item);

    updateSize();
}

void TabTree::updateCollapsedTabs(QList<QString> *tabs) const
{
    tabs->clear();
    for ( QTreeWidgetItemIterator it(topLevelItem(0)); *it; ++it ) {
        auto item = *it;
        if ( isTabGroup(item) && !item->isExpanded() )
            tabs->append( getTabPath(item) );
    }
}

void TabTree::setCollapsedTabs(const QList<QString> &collapsedPaths)
{
    m_collapsedPaths = collapsedPaths;
    for (const auto &path : collapsedPaths) {
        QTreeWidgetItem *item = findTreeItem(path);
        if ( isTabGroup(item) )
            item->setExpanded(false);
    }
}

void TabTree::updateTabIcons(const QHash<QString, QString> &tabIcons)
{
    for ( QTreeWidgetItemIterator it(topLevelItem(0)); *it; ++it ) {
        const QString name = getTabPath(*it);
        const QString icon = tabIcons.value(name);
        setTabIcon(*it, icon);
    }
}

void TabTree::nextTab()
{
    QTreeWidgetItem *item = currentItem();
    if (item != nullptr)
        item = itemBelow(item);

    if (item == nullptr)
        item = topLevelItem(0);

    if (item != nullptr)
        setCurrentItem(item);
}

void TabTree::previousTab()
{
    QTreeWidgetItem *item = currentItem();
    if (item != nullptr)
        item = itemAbove(item);

    if (item == nullptr) {
        item = topLevelItem( topLevelItemCount() - 1 );
        while ( isTabGroup(item) && item->isExpanded() )
            item = item->child( item->childCount() - 1 );
    }

    if (item != nullptr)
        setCurrentItem(item);
}

void TabTree::setCurrentTab(int index)
{
    if (index < 0)
        return;

    QTreeWidgetItem *item = findTreeItem(index);
    if (item != nullptr)
        setCurrentItem(item);
}

void TabTree::moveTab(int from, int to)
{
    m_tabs.move(from, to);
}

void TabTree::adjustSize()
{
    updateSize();
}

QTreeWidgetItem *TabTree::findTreeItem(int index) const
{
    return m_tabs.value(index);
}

QTreeWidgetItem *TabTree::findTreeItem(const QString &path) const
{
    QStringList pathComponents = path.split('/');
    QTreeWidgetItem *parentItem = findLastTreeItem(*this, &pathComponents);
    return pathComponents.isEmpty() ? parentItem : nullptr;
}

int TabTree::getTabIndex(const QTreeWidgetItem *item) const
{
    return (item == nullptr) ? -1 : m_tabs.indexOf( const_cast<QTreeWidgetItem*>(item) );
}

QString TabTree::getTabPath(const QTreeWidgetItem *item) const
{
    QString result;
    const QTreeWidgetItem *parent = item;

    while (parent != nullptr) {
        const QString part = parent->data(0, DataText).toString();
        result.prepend('/');
        result.prepend(part);
        parent = parent->parent();
    }

    result.chop(1);

    return result;
}

bool TabTree::isTabGroup(const QTreeWidgetItem *item) const
{
    return item != nullptr && item->childCount() > 0;
}

bool TabTree::isEmptyTabGroup(const QTreeWidgetItem *item) const
{
    return item->childCount() == 0 && getTabIndex(item) < 0;
}

QSize TabTree::sizeHint() const
{
    return minimumSizeHint();
}

int TabTree::widthCap() const
{
    return m_widthCap;
}

void TabTree::contextMenuEvent(QContextMenuEvent *event)
{
    requestTabMenu(event->pos(), event->globalPos());
    event->accept();
}

void TabTree::mousePressEvent(QMouseEvent *event)
{
    QTreeWidget::mousePressEvent(event);

    // Let the main window handle clicks on the empty area (moves frameless window).
    if ( !indexAt(event->pos()).isValid() )
        event->ignore();
}

void TabTree::dragEnterEvent(QDragEnterEvent *event)
{
    if ( canDropToTab(*event) ) {
        acceptDrag(event);
    } else {
        QTreeWidget::dragEnterEvent(event);
        // Workaround for QTBUG-44939 (Qt 5.4): Don't ignore successive drag move events.
        event->acceptProposedAction();
    }
}

void TabTree::dragMoveEvent(QDragMoveEvent *event)
{
    if ( dropItemsTarget(*event, *this) )
        acceptDrag(event);
    else if ( itemAt(event->position().toPoint()) )
        QTreeWidget::dragMoveEvent(event);
    else
        event->ignore();
}

void TabTree::dropEvent(QDropEvent *event)
{
    const auto current = currentItem();
    if (current == nullptr)
        return;

    const auto targetItem = dropItemsTarget(*event, *this);
    if (targetItem) {
        bool accepted = false;
        emit dropItems( getTabPath(targetItem), event->mimeData(), &accepted );
        if (accepted)
            acceptDrag(event);
    } else if ( itemAt(event->position().toPoint()) ) {
        const QString oldPrefix = getTabPath(current);

        QSet<QTreeWidgetItem*> collapsedItems;
        for ( QTreeWidgetItemIterator it(topLevelItem(0)); *it; ++it ) {
            auto item = *it;
            if ( !item->isExpanded() )
                collapsedItems.insert(item);
        }

        blockSignals(true);
        QTreeWidget::dropEvent(event);
        setCurrentItem(current);
        setItemWidgetSelected(current);
        blockSignals(false);

        // Rename moved item if non-unique.
        QStringList uniqueTabNames;
        const auto parent = current->parent();
        for (int i = 0, count = parent ? parent->childCount() : topLevelItemCount(); i < count; ++i) {
            QTreeWidgetItem *sibling = parent ? parent->child(i) : topLevelItem(i);
            if (sibling != current)
                uniqueTabNames.append( getTabPath(sibling) );
        }

        auto newPrefix = getTabPath(current);
        if ( uniqueTabNames.contains(newPrefix) ) {
            renameToUnique(&newPrefix, uniqueTabNames);
            const QString text = newPrefix.mid( newPrefix.lastIndexOf(QChar('/')) + 1 );
            current->setData(0, DataText, text);
            labelItem(current);
        }

        QList<QTreeWidgetItem*> newTabs;
        QList<int> indexes;
        QList<QPersistentModelIndex> toDelete;
        for ( QTreeWidgetItemIterator it(topLevelItem(0)); *it; ++it ) {
            auto item = *it;
            item->setExpanded( !collapsedItems.contains(item) );
            // Remove empty groups.
            if ( isEmptyTabGroup(item) ) {
                toDelete.append(indexFromItem(item));
            } else {
                const int oldIndex = getTabIndex(item);
                if (oldIndex != -1) {
                    newTabs.append(item);
                    indexes.append(oldIndex);
                }
            }
        }

        for (const auto &index : toDelete) {
            if (!index.isValid())
                continue;

            QTreeWidgetItem *item = itemFromIndex(index);
            if (item)
                deleteItem(item);
        }

        updateSize();

        m_tabs = std::move(newTabs);
        emit tabsMoved(oldPrefix, newPrefix, indexes);
    } else {
        event->ignore();
    }
}

Qt::ToolBarArea TabTree::resizeToolBarArea() const
{
    auto toolBar = qobject_cast<QToolBar*>(parentWidget());
    if (!toolBar || toolBar->isFloating())
        return Qt::NoToolBarArea;

    auto mainWindow = qobject_cast<QMainWindow*>(toolBar->window());
    if (!mainWindow)
        return Qt::NoToolBarArea;

    const auto area = mainWindow->toolBarArea(toolBar);
    switch (area) {
    case Qt::LeftToolBarArea:
    case Qt::RightToolBarArea:
        return area;
    default:
        return Qt::NoToolBarArea;
    }
}

void TabTree::updateResize(int startWidth, qreal dragDistance)
{
    const auto area = resizeToolBarArea();
    if (area == Qt::NoToolBarArea)
        return;

    const int direction = area == Qt::LeftToolBarArea ? 1 : -1;
    const int targetWidth = qMax(
        minimumTabTreeWidth, qRound(startWidth + direction * dragDistance));
    const int widthCap = targetWidth >= m_naturalWidth ? 0 : targetWidth;
    if (widthCap != m_widthCap) {
        m_widthCap = widthCap;
        updateSize();
    }
}

void TabTree::endResize()
{
    saveWidthCap();
}

void TabTree::updateResizeHandle()
{
    const auto area = resizeToolBarArea();
    if (area == Qt::NoToolBarArea) {
        m_resizeHandle->hide();
        return;
    }

    const int x = area == Qt::LeftToolBarArea ? width() - resizeHandleWidth : 0;
    m_resizeHandle->setGeometry(x, 0, resizeHandleWidth, height());
    m_resizeHandle->show();
    m_resizeHandle->raise();
}

void TabTree::updateResizeToolBar()
{
    auto toolBar = qobject_cast<QToolBar*>(parentWidget());
    if (m_resizeToolBar != toolBar) {
        if (m_resizeToolBar) {
            m_resizeToolBar->removeEventFilter(this);
            disconnect(m_resizeToolBar, nullptr, this, nullptr);
        }

        m_resizeToolBar = toolBar;

        if (m_resizeToolBar) {
            m_resizeToolBar->installEventFilter(this);
            connect( m_resizeToolBar, &QToolBar::topLevelChanged,
                     this, [this](bool) { updateResizeHandle(); } );
            connect( m_resizeToolBar, &QToolBar::orientationChanged,
                     this, [this](Qt::Orientation) { updateResizeHandle(); } );
        }
    }

    updateResizeHandle();
}

void TabTree::saveWidthCap() const
{
    setGeometryOptionValue(QString::fromLatin1(widthCapStateOption), m_widthCap);
}

bool TabTree::event(QEvent *event)
{
    if (event->type() == QEvent::ParentChange)
        updateResizeToolBar();

    return QTreeWidget::event(event);
}

bool TabTree::eventFilter(QObject *obj, QEvent *event)
{
    if ( obj == m_resizeToolBar
         && (event->type() == QEvent::Move || event->type() == QEvent::Resize) ) {
        updateResizeHandle();
    }

    if ( obj == verticalScrollBar()
         && (event->type() == QEvent::Show || event->type() == QEvent::Hide) ) {
        updateSize();
    }

    return QTreeWidget::eventFilter(obj, event);
}

void TabTree::resizeEvent(QResizeEvent *event)
{
    QTreeWidget::resizeEvent(event);
    updateResizeHandle();
}

void TabTree::rowsInserted(const QModelIndex &parent, int start, int end)
{
    QTreeWidget::rowsInserted(parent, start, end);

    QList<QTreeWidgetItem *> items;

    for (int row = start; row <= end; ++row) {
        items.clear();
        items.append( parent.isValid() ? itemFromIndex(model()->index(row, 0, parent))
                                       : topLevelItem(row) );
        while ( !items.isEmpty() ) {
            QTreeWidgetItem *item = items.takeLast();
            labelItem(item);

            const int n = item->childCount();
            items.reserve(items.size() + n);
            for (int i = 0; i < n; ++i)
                items.append(item->child(i));
        }
    }
}

void TabTree::showEvent(QShowEvent *event)
{
    QTreeWidget::showEvent(event);

    // Re-apply collapsed state after the first layout. QTreeWidget may
    // auto-expand items during deferred layout before the widget is shown.
    for (const auto &path : m_collapsedPaths) {
        QTreeWidgetItem *item = findTreeItem(path);
        if ( isTabGroup(item) )
            item->setExpanded(false);
    }
    m_collapsedPaths.clear();

    updateResizeToolBar();
    updateSize();
}

void TabTree::onCurrentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous)
{
    emit currentTabChanged( getTabIndex(current) );
    setItemWidgetSelected(current);
    setItemWidgetSelected(previous);
}

void TabTree::updateSize()
{
    m_timerUpdate.start();
}

void TabTree::doUpdateSize()
{
    doItemsLayout();

    const QMargins margins = contentsMargins();
    int w = margins.left() + margins.right();

    // Some styles put scrollbar outside of parent's contents so there is no need
    // to resize parent widget.
    if ( verticalScrollBar()->isVisible() && isInside(verticalScrollBar(), this) )
        w += verticalScrollBar()->width();

    resizeColumnToContents(0);
    const int columnWidth = sizeHintForColumn(0);
    w += columnWidth;
    m_naturalWidth = w;

    const int maxWidth = m_widthCap;
    const bool widthCapped = maxWidth > 0 && w > maxWidth;
    if (widthCapped) {
        const int marginsAndScrollBarWidth = w - columnWidth;
        setColumnWidth( 0, qMax(0, maxWidth - marginsAndScrollBarWidth) );
        w = maxWidth;
    }

    setFixedWidth(w);

    if (widthCapped)
        doItemsLayout();
    updateItemLabels(this);
}

void TabTree::requestTabMenu(QPoint itemPosition, QPoint menuPosition)
{
    QTreeWidgetItem *item = itemAt(itemPosition);
    QString tabPath = getTabPath(item);
    emit tabTreeMenuRequested(menuPosition, tabPath);
}

void TabTree::deleteItem(QTreeWidgetItem *item)
{
    // Recursively remove empty parent item.
    QTreeWidgetItem *parent = item->parent();
    while (parent != nullptr && parent->childCount() == 1 && getTabIndex(parent) < 0) {
        item = parent;
        parent = item->parent();
    }

    delete item;
}
