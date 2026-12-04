/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GTPROCESSDOCKEXTENSIONHOST_H
#define GTPROCESSDOCKEXTENSIONHOST_H

#include "gt_gui_exports.h"

class GtObject;
class QDockWidget;
class QMenu;
class QStackedWidget;
class QTabBar;

namespace gt::gui::detail
{

// Used by the GTlab application to host contributions from GUI modules.
// The exports allow calls across the DLL boundary. This header is not installed.
GT_GUI_EXPORT void initializeProcessDockPages(QStackedWidget* stack,
                                              QTabBar* selector,
                                              QDockWidget* dock);
GT_GUI_EXPORT void addProcessDockAddActions(QMenu& menu, GtObject* target);
GT_GUI_EXPORT void addProcessDockContextActions(QMenu& menu, GtObject* target);

} // namespace gt::gui::detail

#endif // GTPROCESSDOCKEXTENSIONHOST_H
