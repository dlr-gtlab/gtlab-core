/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 21.10.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include <QKeyEvent>

#include "gt_treeview.h"
#include "gt_application.h"

GtTreeView::GtTreeView(QWidget* parent) : QTreeView(parent)
{ }

void
GtTreeView::setViewOptions(gt::gui::ViewKeyHandlingFlags flags)
{
    setProperty("viewOptions", static_cast<int>(flags));
}

gt::gui::ViewKeyHandlingFlags
GtTreeView::viewOptions() const
{
    return gt::gui::ViewKeyHandlingFlags::fromInt(
        property("viewOptions").toInt());
}

void
GtTreeView::keyPressEvent(QKeyEvent* event)
{
    const auto flags = viewOptions();

    if (!flags.testFlag(gt::gui::IgnoreSearchEvent) &&
        gtApp->compareKeyEvent(event, "search"))
    {
        emit searchRequest();
        if (flags.testFlag(gt::gui::ConsumeSearchEvent)) return event->accept();
    }
    else if (!flags.testFlag(gt::gui::IgnoreCopyEvent) &&
             gtApp->compareKeyEvent(event, "copy"))
    {
        emit copyRequest();
        if (flags.testFlag(gt::gui::ConsumeCopyEvent)) return event->accept();
    }
    else if (!flags.testFlag(gt::gui::IgnoreDeleteEvent) &&
             gtApp->compareKeyEvent(event, "delete"))
    {
        emit deleteRequest();
        if (flags.testFlag(gt::gui::ConsumeDeleteEvent)) return event->accept();
    }

    return QTreeView::keyPressEvent(event);
}
