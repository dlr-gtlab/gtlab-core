/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 02.09.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include "gt_processview.h"

#include "gt_application.h"
#include "gt_icons.h"

#include <QKeyEvent>
#include <QScrollBar>

#include <algorithm>
#include <iterator>

namespace
{

constexpr struct
{
    const char* id;
    GtProcessMoveDirection direction;
} moveShortcuts[] = {
    {"moveProcessComponentUp", GtProcessMoveDirection::Up},
    {"moveProcessComponentDown", GtProcessMoveDirection::Down},
    {"moveProcessComponentToParent", GtProcessMoveDirection::ToParent},
    {"moveProcessComponentToNextSubTask",
     GtProcessMoveDirection::ToNextSubTask},
};

} // namespace

GtProcessView::GtProcessView(QWidget* parent) : GtTreeView(parent)
{
    setHeaderHidden(true);
    setAnimated(true);
    setAlternatingRowColors(true);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDragDropMode(InternalMove);
    setDefaultDropAction(Qt::MoveAction);
    setExpandsOnDoubleClick(false);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
}

void
GtProcessView::resizeEvent(QResizeEvent* event)
{
    resizeColumns();

    QTreeView::resizeEvent(event);
}

void
GtProcessView::keyPressEvent(QKeyEvent* event)
{
    if (selectionModel())
    {
        const auto selectedRows = selectionModel()->selectedRows(0);
        if (selectedRows.size() == 1)
        {
            const auto begin = std::begin(moveShortcuts);
            const auto end = std::end(moveShortcuts);
            const auto match =
                std::find_if(begin, end, [event](const auto& shortcut) {
                    return gtApp->compareKeyEvent(event, shortcut.id,
                                                  "GtProcessDock");
                });

            if (match != end)
            {
                emit moveProcessElement(selectedRows.constFirst(),
                                        match->direction);
                event->accept();
                return;
            }
        }

        QList<QModelIndex> indexes = selectionModel()->selectedIndexes();

        if (indexes.size() == 2)
        {
            QModelIndex index = indexes.first();

            if (gtApp->compareKeyEvent(event, "runProcess", "GtProcessDock"))
            {
                if (index.isValid())
                {
                    emit runTaskElement(index);
                    event->accept();
                    return;
                }
            }

            if (gtApp->compareKeyEvent(event, "copy", "Core"))
            {
                if (index.isValid())
                {
                    emit copyProcessElement(index);
                    event->accept();
                    return;
                }
            }
            if (gtApp->compareKeyEvent(event, "paste", "Core"))
            {
                emit pasteProcessElement(index);
                return;
            }

            if (gtApp->compareKeyEvent(event, "cut", "Core"))
            {
                if (index.isValid())
                {
                    emit cutProcessElement(index);
                    event->accept();
                    return;
                }
            }

            if (gtApp->compareKeyEvent(event, "clone", "Core"))
            {
                if (index.isValid())
                {
                    emit cloneProcessElement(index);
                    event->accept();
                    return;
                }
            }

            if (gtApp->compareKeyEvent(event, "rename", "Core"))
            {
                if (index.isValid())
                {
                    emit renameProcessElement(index);
                    event->accept();
                    return;
                }
            }
        }

        if (gtApp->compareKeyEvent(event, "delete"))
        {
            emit deleteProcessElements(indexes);
            return;
        }

        if (gtApp->compareKeyEvent(event, "skipProcess", "GtProcessDock"))
        {
            emit skipCalculatorElements(indexes, true);
            event->accept();
            return;
        }

        if (gtApp->compareKeyEvent(event, "unskipProcess", "GtProcessDock"))
        {
            emit skipCalculatorElements(indexes, false);
            event->accept();
            return;
        }
    }

    GtTreeView::keyPressEvent(event);
}

void
GtProcessView::mousePressEvent(QMouseEvent* event)
{
    QTreeView::mousePressEvent(event);

    QModelIndex index = indexAt(event->pos());

    if (!index.isValid())
    {
        if (!gtApp->currentProject()) return;

        assert(selectionModel());

        clearSelection();
        selectionModel()->setCurrentIndex(index, QItemSelectionModel::Select);
        emit clicked(index);
    }
}

void
GtProcessView::resizeColumns()
{
    setColumnWidth(1, 20);

    int delta = 0;

    if (verticalScrollBar()->isVisible())
    {
        delta = verticalScrollBar()->width();
    }

    int stateIconSpace = 2 * gt::gui::icon::standardSizeSmall().width();

    setColumnWidth(0, width() - stateIconSpace - delta - 10);
}
