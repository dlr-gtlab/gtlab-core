/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 28.10.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include <QApplication>
#include <QPainter>
#include <QHeaderView>
#include <QScrollBar>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMenu>
#include <QClipboard>

#include <gt_logging.h>
#include "gt_abstractpropertyitem.h"
#include "gt_application.h"
#include "gt_propertytreeview.h"
#include "gt_propertymodel.h"
#include "gt_treefiltermodel.h"
#include "gt_propertyiddelegate.h"
#include "gt_propertyvaluedelegate.h"
#include "gt_propertyunitdelegate.h"
#include "gt_icons.h"
#include "gt_propertystructcontainer.h"


namespace
{
    /// make expand state as requested by the data model
    void
    restoreDefaultExpandStates(QTreeView* view, const QModelIndex& parent = QModelIndex())
    {
        QAbstractItemModel* model = view->model();
        if (!model) return;

        int rowCount = model->rowCount(parent);
        for (int row = 0; row < rowCount; ++row)
        {
            QModelIndex idx = model->index(row, 0, parent);

            // Retrieve the property from the model
            bool collapsedByDefault = idx.data(GtPropertyModel::DefaultCollapseRole).toBool();

            // Collapse or expand accordingly
            if (collapsedByDefault)
                view->collapse(idx);
            else
                view->expand(idx);

            // Recursively handle children
            restoreDefaultExpandStates(view, idx);
        }
    }
}

GtPropertyTreeView::GtPropertyTreeView(GtObject* scope,
                                       QWidget* parent) :
    GtTreeView(parent)
{
    setAlternatingRowColors(true);
    setEditTriggers(QAbstractItemView::AllEditTriggers);
    setRootIsDecorated(false);
    setAnimated(true);

    setDragDropMode(DropOnly);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropOverwriteMode(true);

    setContextMenuPolicy(Qt::CustomContextMenu);

    connect(this, SIGNAL(collapsed(QModelIndex)),
            SLOT(onCollapsed(QModelIndex)));
    connect(this, SIGNAL(expanded(QModelIndex)),
            SLOT(onExpanded(QModelIndex)));

    header()->setDefaultSectionSize(20);

    GtPropertyIdDelegate* idDelegate = new GtPropertyIdDelegate(this);
    GtPropertyValueDelegate* valDelegate = new GtPropertyValueDelegate(this);
    GtPropertyUnitDelegate* unitDelegate = new GtPropertyUnitDelegate(this);

    setItemDelegateForColumn(0, idDelegate);
    setItemDelegateForColumn(1, unitDelegate);
    setItemDelegateForColumn(2, valDelegate);

    m_model = new GtPropertyModel(scope, this);
    m_filterModel = new GtTreeFilterModel(m_model);
    m_filterModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_filterModel->setSourceModel(m_model);

    setModel(m_filterModel);

    connect(m_filterModel, SIGNAL(modelReset()), SLOT(setRootsSpanned()));
    connect(m_filterModel, &QAbstractItemModel::modelReset, this,
            [this]() { restoreDefaultExpandStates(this); });
    connect(m_filterModel, SIGNAL(rowsInserted(QModelIndex,int,int)),
            SLOT(setRootsSpanned()));
    connect(idDelegate, SIGNAL(deleteRequested(QModelIndex)),
            SLOT(onDeleteRequested(QModelIndex)));

    connect(this, SIGNAL(customContextMenuRequested(const QPoint &)),
            this, SLOT(onCustomContextMenu(const QPoint &)));
}

void
GtPropertyTreeView::resizeColumns()
{
    resizeColumnToContents(0);
    resizeColumnToContents(1);

    setColumnWidth(0, columnWidth(0) + 10);
    setColumnWidth(1, columnWidth(1) + 10);
}

GtTreeFilterModel*
GtPropertyTreeView::filterModel()
{
    return m_filterModel;
}

GtPropertyModel*
GtPropertyTreeView::propertyModel()
{
    return m_model;
}

QModelIndex
GtPropertyTreeView::mapToSource(const QModelIndex& index)
{
    if (!index.isValid())
    {
        return {};
    }

    if (index.model() != m_filterModel)
    {
        return {};
    }

    return  m_filterModel->mapToSource(index);
}

QModelIndex
GtPropertyTreeView::mapFromSource(const QModelIndex& index)
{
    if (!index.isValid())
    {
        return {};
    }

    if (index.model() != m_model)
    {
        return {};
    }

    return  m_filterModel->mapFromSource(index);
}

void
GtPropertyTreeView::setObject(GtObject* obj, bool processEvents)
{
    if (m_model->object() != obj)
    {
        m_model->setObject(obj);

        if (processEvents)
        {
            /// Fix to handle signals from resetting the model
            QCoreApplication::processEvents();
        }
        
        restoreDefaultExpandStates(this);
        resizeColumns();
    }
}

void
GtPropertyTreeView::setObject(GtObject* obj,
                              GtPropertyStructContainer& container,
                              bool processEvents)
{
    if (m_model->object() == obj)
    {
        return;
    }

    m_model->setObject(obj, container);

    if (processEvents)
    {
        /// Fix to handle signals from resetting the model
        QCoreApplication::processEvents();
    }

    if (container.size() < 5)
    {
        expandAll();
    }

    resizeColumns();
}

void
GtPropertyTreeView::setProperty(GtObject* obj, GtAbstractProperty* property)
{
    m_model->setProperty(obj, property);
    expandAll();
    resizeColumns();
}

void
GtPropertyTreeView::setProperties(GtObject* obj, const QList<GtPropertySelection>& selection)
{
    m_model->setProperties(obj, selection);
    expandAll();
    resizeColumns();
}

void
GtPropertyTreeView::setScope(GtObject* project)
{
    if (!m_model)
    {
        return;
    }

    m_model->setScope(project);
}

void
GtPropertyTreeView::setCategoryFilter(const QStringList& filter)
{
    if (filter.isEmpty())
    {
        return;
    }

    if (!m_model)
    {
        return;
    }

    m_model->setCategoryFilter(filter);
}

void
GtPropertyTreeView::resizeEvent(QResizeEvent* event)
{
    GtTreeView::resizeEvent(event);
}

void
GtPropertyTreeView::mousePressEvent(QMouseEvent* event)
{

    GtTreeView::mousePressEvent(event);
}

QModelIndex
GtPropertyTreeView::moveCursor(QAbstractItemView::CursorAction cursorAction,
                               Qt::KeyboardModifiers modifiers)
{
    /*
     * TODO: Needs own implementation to automatically select the next
     * editable element when the Tab key is pressed.
     * If the next element is not editable, it is necessary to search
     * for the next editable element.
     */
    return GtTreeView::moveCursor(cursorAction, modifiers);
}

void
GtPropertyTreeView::onCollapsed(const QModelIndex& index)
{
    if (!index.isValid())
    {
        return;
    }

    if (!model())
    {
        return;
    }

    bool isCategory = index.data(GtPropertyModel::CategoryRole).toBool();

    if (isCategory)
    {
        bool isMonitoring =
            index.data(GtPropertyModel::MonitoringRole).toBool();

        if (isMonitoring)
        {
            model()->setData(index, gt::gui::icon::collapsedColorized(),
                             Qt::DecorationRole);
        }
        else
        {
            model()->setData(index, gt::gui::icon::collapsed(),
                             Qt::DecorationRole);
        }
    }
}

void
GtPropertyTreeView::onExpanded(const QModelIndex& index)
{
    if (!index.isValid())
    {
        return;
    }

    if (!model())
    {
        return;
    }

    bool isCategory = index.data(GtPropertyModel::CategoryRole).toBool();

    if (isCategory)
    {
        bool isMonitoring =
            index.data(GtPropertyModel::MonitoringRole).toBool();

        if (isMonitoring)
        {
            model()->setData(index, gt::gui::icon::uncollapsedColorized(),
                             Qt::DecorationRole);
        }
        else
        {
            model()->setData(index, gt::gui::icon::uncollapsed(),
                             Qt::DecorationRole);
        }
    }
}

void
GtPropertyTreeView::setRootsSpanned()
{
    for (int i = 0; i < m_filterModel->rowCount(); ++i)
    {
        setFirstColumnSpanned(i, QModelIndex(), true);
    }
}

void
GtPropertyTreeView::onDeleteRequested(const QModelIndex& idx)
{
    QModelIndex sidx = mapToSource(idx);

    if (!sidx.isValid() || sidx.parent().isValid())
    {
        return;
    }

    m_model->removeStructContainerEntry(sidx);
}

void
GtPropertyTreeView::onCustomContextMenu(const QPoint& point)
{
    QModelIndex index = indexAt(point);

    if (!index.isValid()) return;

    // value element of the propety item
    if (index.column() == 2)
    {
        QMenu contextMenu;
        QAction* copyAction = contextMenu.addAction(gt::gui::icon::copy(),
                                                    tr("Copy"));
        copyAction->setShortcutContext(Qt::ShortcutContext::WidgetShortcut);
        copyAction->setShortcut(gtApp->getShortCutSequence("copy"));

        QAction* a = contextMenu.exec(viewport()->mapToGlobal(point));

        if (a == copyAction)
        {
            QVariant val = index.data();

            QApplication::clipboard()->setText(val.toString());
        }
    }
}

