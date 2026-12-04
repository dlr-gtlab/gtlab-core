/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 *
 *  Author: Marius Bröcker <marius.broecker@dlr.de>
 */

#include "gt_guitablayoutadapter.h"

#include <gt_algorithms.h>
#include <gt_application.h>
#include <gt_icons.h>
#include <gt_mdiitem.h>
#include <gt_mdiwidget.h>
#include <gt_qmltoolbar.h>
#include <gt_tabwidget.h>

#include <QHBoxLayout>
#include <QPushButton>
#include <QTabBar>
#include <QVBoxLayout>

namespace
{

/// returns standardized window title
inline QString
windowTitle(GtMdiItem& item)
{
    return QStringLiteral("GTlab - ") + item.objectName();
}

} // namespace

void
GtGuiTabLayoutAdapter::setTabButtons(int index, GtMdiItem& guiItem,
                                     GtMdiWidget& widget)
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

    connect(closeBtn, &QPushButton::clicked, &widget, &QObject::deleteLater);
    connect(undockBtn, &QPushButton::clicked, this,
            [this, guiItem = QPointer<GtMdiItem>(&guiItem),
             widget = QPointer<GtMdiWidget>(&widget)] {
                if (guiItem && widget) undockItem(*guiItem, *widget);
            });
    m_tab->tabBar()->setTabButton(index, QTabBar::RightSide, layoutWidget);
}

void
GtGuiTabLayoutAdapter::undockItem(GtMdiItem& guiItem, GtMdiWidget& widget)
{
    const int index = m_tab->indexOf(&widget);
    if (index < 0) return;

    const QPoint pos = widget.mapToGlobal(QPoint{});
    QSize size = widget.size();

    auto* window = new GtMdiWidget;
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowIcon(widget.windowIcon());
    window->setWindowTitle(widget.windowTitle());
    connect(&widget, &QWidget::windowTitleChanged, window,
            &QWidget::setWindowTitle);
    connect(&widget, &GtMdiWidget::widgetAboutToBeDeleted, window,
            &QObject::deleteLater);

    auto* layout = new QVBoxLayout(window);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    if (!guiItem.toolbarActions().empty())
    {
        auto* toolbar = new GtQmlToolbar(window);
        auto* group = new GtQmlToolbarGroup(tr("Edit"),
                                            guiItem.toolbarActions(), toolbar);
        toolbar->addToolbarGroup(group);
        toolbar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        toolbar->setDarkMode(gtApp->inDarkMode());
        connect(gtApp, &GtApplication::themeChanged, toolbar,
                &GtQmlToolbar::setDarkMode);
        connect(group, &GtQmlToolbarGroup::visibleChanged, toolbar,
                [toolbar, group] { toolbar->setVisible(group->isVisible()); });
        connect(&widget, &GtMdiWidget::widgetAboutToBeDeleted, group,
                [group] { group->setListData({}); });
        toolbar->setVisible(group->isVisible());
        layout->addWidget(toolbar);
        if (group->isVisible()) size.rheight() += toolbar->sizeHint().height();
    }

    setContainingWidget(guiItem, window);
    m_tab->removeTab(index);
    layout->addWidget(&widget, 1);
    widget.show();

    // Defer reparenting until the window's hide event has finished.
    connect(
        window, &GtMdiWidget::redockWidget, this,
        [this, guiItem = QPointer<GtMdiItem>(&guiItem),
         widget = QPointer<GtMdiWidget>(&widget),
         window = QPointer<GtMdiWidget>(window)] {
            if (!m_tab || !guiItem || !widget || !window) return;

            widget->setParent(m_tab);
            delete window;
            setContainingWidget(*guiItem, widget);
            const int index = m_tab->addTab(widget, widget->windowIcon(),
                                            guiItem->objectName());
            setTabButtons(index, *guiItem, *widget);
            m_tab->setCurrentIndex(index);
        },
        Qt::QueuedConnection);

    window->move(pos);
    window->resize(size);
    window->show();
}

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
GtGuiTabLayoutAdapter::focus(const QString& itemId)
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

    int idx = m_tab->addTab(widget, guiItem.icon(), guiItem.objectName());
    assert(idx >= 0);

    setTabButtons(idx, guiItem, *widget);

    m_openItems.insert(widget, &guiItem);
    triggerInitialization(guiItem);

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
GtGuiTabLayoutAdapter::item(const QString& itemId)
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
GtGuiTabLayoutAdapter::itemFromWidget(QWidget& widget)
{
    auto entry =
        std::find_if(m_openItems.keyValueBegin(), m_openItems.keyValueEnd(),
                     [&widget](auto entry) {
                         return entry.second->containingWidget() == &widget;
                     });
    return (entry != m_openItems.keyValueEnd()) ? entry->second : nullptr;
}

GtMdiItem*
GtGuiTabLayoutAdapter::currentItem()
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
GtGuiTabLayoutAdapter::onObjectNameChanged(GtMdiItem* guiItem)
{
    assert(!isNull());
    assert(guiItem);

    guiItem->widget()->setWindowTitle(windowTitle(*guiItem));

    int index = m_tab->indexOf(guiItem->widget());
    if (index < 0) return;
    m_tab->setTabText(index, guiItem->objectName());
}
