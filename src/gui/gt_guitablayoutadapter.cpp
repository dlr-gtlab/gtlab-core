/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 *
 *  Author: Marius Bröcker <marius.broecker@dlr.de>
 */

#include "gt_guitablayoutadapter.h"

#include <gt_tabwidget.h>
#include <gt_mdiitem.h>
#include <gt_mdiwidget.h>
#include <gt_algorithms.h>
#include <gt_icons.h>
#include <gt_application.h>

#include <QTabBar>
#include <QPushButton>
#include <QHBoxLayout>
#include <QApplication>

namespace
{

/// returns standardized window title
inline QString
windowTitle(const GtMdiItem& item)
{
    return QStringLiteral("GTlab - ") + item.objectName();
}

/// helper function to make tab buttons
QWidget*
makeTabButtons(QPointer<GtTabWidget> tabWidget, QPointer<GtMdiWidget> mdiWidget,
               QPointer<GtMdiItem> mdiItem)
{
    // set custom close button
    auto* closeBtn = new QPushButton;
    closeBtn->setIconSize(QSize{14, 14});
    closeBtn->resize(QSize(14, 14));
    closeBtn->setIcon(gt::gui::icon::close());
    closeBtn->setFlat(true);
    // for identification in gui tests
    closeBtn->setObjectName(
        QStringLiteral("MdiTabCloseBtn")); // <- name needed for GUI Tests

    auto* undockBtn = new QPushButton;
    undockBtn->setIconSize(QSize{14, 14});
    undockBtn->resize(QSize(14, 14));
    undockBtn->setIcon(gt::gui::icon::dock());
    undockBtn->setFlat(true);

    if (!gtApp || !gtApp->devMode())
    {
        undockBtn->hide();
    }

    auto* buttonLay = new QHBoxLayout;
    buttonLay->setContentsMargins(0, 0, 0, 0);
    buttonLay->addWidget(undockBtn);
    buttonLay->addWidget(closeBtn);

    auto* layoutWidget = new QWidget;
    layoutWidget->setLayout(buttonLay);

    QObject::connect(closeBtn, &QPushButton::clicked, mdiWidget,
                     &QObject::deleteLater);

    QObject::connect(undockBtn, &QPushButton::clicked, mdiWidget,
                     [tabWidget, mdiItem, mdiWidget]() {
                         assert(mdiItem);
                         assert(mdiWidget);
                         // get widget size
                         QWidget* current = tabWidget->currentWidget();
                         assert(current);
                         QSize size = current->size();
                         // get screen pos
                         QPoint pos = mdiWidget->mapToGlobal(mdiWidget->pos());
                         // automatically undocks widget
                         mdiWidget->setParent(nullptr);
                         assert(!tabWidget->contains(mdiWidget));
                         mdiWidget->setAttribute(Qt::WA_DeleteOnClose, true);
                         mdiWidget->setWindowIcon(mdiWidget->windowIcon());
                         mdiWidget->setWindowTitle(windowTitle(*mdiItem));
                         mdiWidget->move(pos);
                         mdiWidget->resize(size);
                         mdiWidget->show();
                     });

    return layoutWidget;
};

/// helper function to setup redock action
void
setupRedockAction(int idx, QPointer<GtTabWidget> tabWidget,
                  QPointer<GtMdiWidget> mdiWidget, QPointer<GtMdiItem> mdiItem)
{
    tabWidget->tabBar()->setTabButton(
        idx, QTabBar::RightSide, makeTabButtons(tabWidget, mdiWidget, mdiItem));

    QObject::connect(
        mdiWidget, &GtMdiWidget::redockWidget, tabWidget,
        [tabWidget, mdiItem, mdiWidget]() {
            // widget may be deleted during queuing of signal
            if (!mdiWidget) return;

            assert(!mdiWidget->parent());
            assert(tabWidget && !tabWidget->contains(mdiWidget));

            // add tab
            int idx = tabWidget->addTab(mdiWidget, mdiWidget->windowIcon(),
                                        mdiItem->objectName());

            assert(idx >= 0);
            tabWidget->tabBar()->setTabButton(
                idx, QTabBar::RightSide,
                makeTabButtons(tabWidget, mdiWidget, mdiItem));
            tabWidget->setCurrentIndex(idx);
        },
        Qt::QueuedConnection); // <- this prohibits crash in drawing procedure
}

} // namespace

GtGuiTabLayoutAdapter::GtGuiTabLayoutAdapter(GtTabWidget& tabWidget) :
    m_tab(&tabWidget)
{
    connect(m_tab, &QTabWidget::tabCloseRequested, this,
            &GtGuiTabLayoutAdapter::onTabCloseRequested);
}

bool
GtGuiTabLayoutAdapter::isNull() const noexcept
{
    return !m_tab;
}

void
GtGuiTabLayoutAdapter::focus(const QString& itemId) const
{
    if (isNull() || itemId.isEmpty()) return;

    auto entry = std::find_if(m_openItems.keyValueBegin(),
                              m_openItems.keyValueEnd(), [&itemId](auto entry) {
                                  return entry.second &&
                                         entry.second->currentId() == itemId;
                              });
    if (entry == m_openItems.keyValueEnd()) return;

    int index = m_tab->indexOf(entry->first);
    if (index < 0) return;

    QWidget* widget = m_tab->widget(index);
    assert(widget);

    m_tab->setCurrentIndex(index);
    widget->setFocus();
}

bool
GtGuiTabLayoutAdapter::addItem(GtMdiItem& guiItem)
{
    if (isNull()) return false;

    auto widget = qobject_cast<GtMdiWidget*>(guiItem.widget());
    if (!widget) return false;

    bool isDuplicate = itemFromWidget(*widget);
    if (isDuplicate) return false;

    widget->setParent(m_tab);
    widget->setWindowIcon(guiItem.icon());
    widget->setWindowTitle(windowTitle(guiItem));
    setContainingWidget(guiItem, widget);

    m_openItems.insert(widget, &guiItem);

    triggerInitialization(guiItem);

    int idx = m_tab->addTab(widget, guiItem.icon(), guiItem.objectName());
    assert(idx >= 0);

    setupRedockAction(idx, m_tab, widget, &guiItem);

    connect(
        widget, &GtMdiWidget::widgetAboutToBeDeleted, this,
        [this, widget]() {
            auto iter = m_openItems.find(widget);
            if (iter != m_openItems.end()) m_openItems.erase(iter);
        },
        Qt::DirectConnection);

    connect(&guiItem, &QObject::objectNameChanged, this,
            [this, &guiItem]() { onObjectNameChanged(&guiItem); });

    m_tab->setCurrentIndex(idx);

    widget->show();
    triggerShowEvent(guiItem);

    return true;
}

GtMdiItem*
GtGuiTabLayoutAdapter::item(const QString& itemId) const
{
    if (isNull() || itemId.isEmpty()) return nullptr;

    auto entry = std::find_if(m_openItems.keyValueBegin(),
                              m_openItems.keyValueEnd(), [&itemId](auto entry) {
                                  return entry.second &&
                                         entry.second->currentId() == itemId;
                              });
    if (entry == m_openItems.keyValueEnd()) return nullptr;

    return entry->second;
}

GtMdiItem*
GtGuiTabLayoutAdapter::itemFromWidget(QWidget& widget) const
{
    auto entry =
        std::find_if(m_openItems.keyValueBegin(), m_openItems.keyValueEnd(),
                     [&widget](auto entry) {
                         return entry.second->containingWidget() == &widget;
                     });
    return (entry != m_openItems.keyValueEnd()) ? entry->second : nullptr;
}

GtMdiItem*
GtGuiTabLayoutAdapter::currentItem() const
{
    if (isNull() || !m_tab->currentWidget()) return nullptr;
    return itemFromWidget(*m_tab->currentWidget());
}

void
GtGuiTabLayoutAdapter::closeAll()
{
    // deleting entry causes container to invalidate iterators -> needs copy
    auto copy = m_openItems;
    std::for_each(copy.keyValueBegin(), copy.keyValueEnd(), [](auto entry) {
        // destroys widget too
        delete entry.second;
    });
    m_openItems.clear();
}

void
GtGuiTabLayoutAdapter::onTabCloseRequested(int idx)
{
    if (isNull()) return;

    if (QWidget* w = m_tab->widget(idx))
    {
        m_tab->removeTab(idx);
        delete w;

        // focus the new current widget to recieve input etc.
        if (QWidget* next = m_tab->currentWidget())
        {
            next->setFocus();
        }
    }
}

void
GtGuiTabLayoutAdapter::onObjectNameChanged(GtMdiItem* itemObj)
{
    assert(!isNull());
    assert(itemObj);

    itemObj->widget()->setWindowTitle(windowTitle(*itemObj));

    int index = m_tab->indexOf(itemObj->widget());
    if (index < 0) return;
    m_tab->setTabText(index, itemObj->objectName());
}
