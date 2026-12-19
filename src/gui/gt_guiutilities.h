/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 1.3.2023
 *  Author: Marius Bröcker (AT-TWK)
 *  E-Mail: marius.broecker@dlr.de
 */

#ifndef GTGUIUTILITIES_H
#define GTGUIUTILITIES_H

#include <QModelIndex>

#include "gt_gui_exports.h"
#include "gt_version.h"

#include <functional>

#include <QFlags>

class QAction;
class QMenu;
class QKeyEvent;
class QTreeView;
class QAbstractItemView;

class GtObject;
class GtObjectUIAction;
namespace gt
{

namespace gui
{
/**
 * @brief The theme enum
 */
enum class ApplicationTheme
{
    Bright = 0,
    Dark = 1,
    Invalid = 32,

    bright GT_DEPRECATED_ATTR(2, 2, "use `Bright` instead") = Bright,
    dark GT_DEPRECATED_ATTR(2, 2, "use `Dark` instead") = Dark,
    invalid GT_DEPRECATED_ATTR(2, 2, "use `Invalid` instead") = Invalid,
};
using applicationTheme GT_DEPRECATED_ATTR(
    2, 2, "use `ApplicationTheme` instead") = ApplicationTheme;

/// Key event handling for `GtTreeView`, `GtListView`, and `GtTableView`.
/// Per event: Ignore > Consume > Default (pass-through).
enum ViewKeyHandlingFlag : int
{
    /// Default handling for all events (pass-through)
    DefaultKeyHandling = 0,
    /// Do not check the "search" shortcut and do not emit searchRequest()
    IgnoreSearchEvent  = 1 << 0,
    /// Emit searchRequest() and skip the base class implementation
    ConsumeSearchEvent = 1 << 1,
    /// Do not check the "copy" shortcut and do not emit copyRequest()
    IgnoreCopyEvent    = 1 << 2,
    /// Emit copyRequest() and skip the base class implementation
    /// (prevents Qt's default copy from overwriting the clipboard)
    ConsumeCopyEvent   = 1 << 3,
    /// Do not check the "delete" shortcut and do not emit deleteRequest()
    IgnoreDeleteEvent  = 1 << 4,
    /// Emit deleteRequest() and skip the base class implementation
    ConsumeDeleteEvent = 1 << 5
};

using ViewKeyHandlingFlags = QFlags<ViewKeyHandlingFlag>;
Q_DECLARE_OPERATORS_FOR_FLAGS(ViewKeyHandlingFlags)

/**
 * @brief return the current theme of the application
 *
 * @return the value of the theme enum and bright as default for
 * invalid or undefined setups
 */
GT_GUI_EXPORT gt::gui::ApplicationTheme theme();

/**
 * @brief function to check for dark theme
 * @return true if the current theme of the application is
 * the basic dark theme
 */
GT_GUI_EXPORT bool isApplicationDarkTheme();

/**
 * @brief Returns a list of items that are derived of type `T`.
 * @param o Object that has method `items()` (uch as a QGraphicsScene).
 * @return List of items derived of `T`.
 */
template <class T, class Obj>
QList<T> findGraphicsItems(Obj& o)
{
    QList<T> retval;

    for (auto* item : o.items())
    {
        T obj = dynamic_cast<T>(item);

        if (obj)
        {
            retval.append(obj);
        }
    }

    return retval;
}

/**
 * @brief Adds the actions to the menu. Uses the order priority of each
 * action to insert the action at the corresponding poistion in the menu.
 * @param actions Actions to add
 * @param menu Menu to add actions to.
 * @param obj Object to pass to action methods
 * @pram parent Optional parent object used to invoke object ui actions on
 */
GT_GUI_EXPORT void addToMenu(const QList<GtObjectUIAction>& actions,
                             QMenu& menu,
                             GtObject* obj,
                             QObject* parent = {});

/// overload for std::initializer_list to avoid heap allocation
GT_GUI_EXPORT void addToMenu(std::initializer_list<GtObjectUIAction> actions,
                             QMenu& menu, GtObject* obj, QObject* parent = {});

/**
 * @brief Adds the action to the menu. Uses the order priority of the
 * action to insert the action at the corresponding poistion in the menu.
 *
 * Usage:
 *
 *  QMenu menu(this);
 *
 *  auto action = gt::gui::makeAction("My Action Text", myActionMethod)
 *      .setIcon(...)
 *      .setVisibilityMethod(...);
 *
 *  gt::gui::addToMenu(action, menu, nullptr);
 *
 *  menu.exec(QCursor::pos());
 *
 * @param actions Action to add
 * @param menu Menu to add action to.
 * @param obj Object to pass to action method
 * @pram parent Optional parent object used to invoke object ui actions on
 */
GT_GUI_EXPORT void addToMenu(const GtObjectUIAction& action,
                             QMenu& menu,
                             GtObject* obj,
                             QObject* parent = {});

/**
 * @brief Sets the order priority of the given action. An action with a lower
 * priority 'x' prepends all actions with a higher prority > x.
 * Does not automatically sort the action according to its priority if its
 * already added to a menu.
 * @param action Action
 * @param priority New order priority of the action
 */
GT_GUI_EXPORT void setOrderPriority(QAction& action, int priority);

/**
 * @brief Creates a new import menu based on the registered importers and
 * adds it to the menu. Returns a pointer to new menu, which can be used to
 * hide or disable it. Ownership is already transfered to the base mneu.
 * @param menu Menu to add import menu to
 * @param obj Object to create import menu for
 * @return Pointer to menu. May be null if no importers are registered
 */
GT_GUI_EXPORT QMenu* addImportMenu(QMenu& menu, GtObject& obj);

/**
 * @brief Creates a new export menu based on the registered exporters and
 * adds it to the menu. Returns a pointer to new menu, which can be used to
 * hide or disable it. Ownership is already transfered to the base mneu.
 * @param menu Menu to add export menu to
 * @param obj Object to create import menu for
 * @return Pointer to menu. May be null if no importers are registered
 */
GT_GUI_EXPORT QMenu* addExportMenu(QMenu& menu, GtObject& obj);

/**
 * @brief Creates a default delete action, that deletes the object from the
 * datamodel (only if the object is deletable)
 * @param obj Object to create delete action for
 * @return Delete action. Note: May be empty if the object is not deletable
 */
GT_GUI_EXPORT GtObjectUIAction makeDeleteAction(GtObject& obj);

/**
 * @brief Creates a default rename action, that renames the object from the
 * datamodel (only if the object is renameable)
 * @param obj Object to rename
 * @param idx Index of the object in the view (mapped to view model)
 * @param view View object
 * @return Rename action. Note: May be empty if the object is not renameable or
 * the index is invalid
 */
GT_GUI_EXPORT GtObjectUIAction makeRenameAction(GtObject& obj,
                                                QModelIndex const& idx,
                                                QAbstractItemView& view);

/**
 * @brief Adds the object's context-menu actions in priority order.
 *
 * @code{.cpp}
 * QMenu menu(this);
 * if (gt::gui::makeObjectContextMenu(menu, *obj, index, m_view))
 * {
 *     menu.exec(QCursor::pos());
 * }
 * @endcode
 *
 * @param menu Menu to populate.
 * @param obj Object for which the menu is built.
 * @param idx Model index of the object in @p view, used for inline renaming.
 * @param view View used for inline renaming. May be null.
 * @param deleteRequestHandler Called with the target object when the user
 * triggers the Delete action. A custom handler replaces default deletion and
 * is responsible for any confirmation and for deleting the object. An empty
 * handler uses the default deletion behavior.
 * @return Number of visible actions, excluding separators.
 */
GT_GUI_EXPORT int makeObjectContextMenu(
    QMenu& menu, GtObject& obj, const QModelIndex& idx = {},
    QAbstractItemView* view = nullptr,
    std::function<void(GtObject*)> deleteRequestHandler = {});

/**
 * @brief Handles a double click on the object using the correct object ui
 * (e.g opens the prefered MDI item).
 * Should be called when implementing a view that displays GtObjects and a
 * double click was triggered.
 * @param obj Object that was double clicked
 */
GT_GUI_EXPORT void handleObjectDoubleClick(GtObject& obj);

/**
 * @brief Handles the key event for a GtObject. (i.e. invokes the correct
 * action of the ObjectUI for the keyevent). Can be used in a custom
 * keyPressEvent for views that displays GtObjects. Optionally one may pass an
 * index and view parameter which are required for certain shortcuts.
 *
 * Usage:
 *
 *
 * MyWidget::keyPressEvent(QKeyEvent* event)
 * {
 *     QModelIndex index = selectedIndex(...);
 *     GtObject* obj = mapToObject(index);
 *
 *     if (!obj) return;
 *
 *     gt::gui::handleObjectKeyEvent(*event, *obj, index, m_view);
 * }
 *
 * @param event Key event.
 * @param obj Object to fetch the object uis froms.
 * @param idx Index of the object in the view.
 * @param view View. View, required for certain shortcuts
 * @return
 */
GT_GUI_EXPORT void handleObjectKeyEvent(QKeyEvent& event,
                                        GtObject& obj,
                                        const QModelIndex& idx = {},
                                        QAbstractItemView* view = {});

} // namespace gui

} // namespace gt

#endif // GTGUIUTILITIES_H
