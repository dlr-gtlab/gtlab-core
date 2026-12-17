/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 *
 *  Author: Marius Bröcker <marius.broecker@dlr.de>
 */

#ifndef GT_GUILAUNCHER_H
#define GT_GUILAUNCHER_H

#include "gt_gui_exports.h"

#include <gt_platform.h>
#include <gt_globals.h>

#include <QObject>
#include <QPointer>

class GtObject;
class GtMdiItem;
class GtQmlAction;
class GtGuiLayoutAdapter;

class GT_GUI_EXPORT GtGuiLauncher final : public QObject
{
    friend class GtMainWin;
    friend class GtMdiLauncher;

public:
    ~GtGuiLauncher() noexcept override;

    /**
     * @brief Returns the current instance of this launcher
     * @return Self
     */
    GT_NO_DISCARD
    static GtGuiLauncher& instance() noexcept;

    /**
     * @brief setFocus
     * @param mdiId
     */
    void focus(const QString& itemId) const;

    /**
     * @brief Calls print routine of current gui item.
     */
    void printCurrentWindow() const;

    /**
     * @brief print
     * @param widget
     */
    void print(QWidget* widget) const;

    /**
     * @brief Returns true if current gui item is printable.
     * @return Is printable
     */
    bool isCurrentWindowPrintable() const;

    /**
     * @brief Returns true if gui item for given subwindow is printable.
     * @param widget
     * @return Is printable
     */
    bool isPrintable(QWidget* widget) const;

    /**
     * @brief Returns the toolbar actions of the currently opened gui item,
     * which should be placed into the editor context of the main toolbar.
     * @param widget The widget of the currently opened tab (from the gui item)
     * @return The list of actions
     */
    std::vector<GtQmlAction*> toolbarActions(QWidget* widget) const;

    /**
     * @brief Closes all active Gui items.
     */
    void closeAll() const;

    /**
     * @brief Closes the gui item matching the given id. The gui item will be
     * removed in the next event loop iteration.
     * @param itemId Item id
     * @return Returns `true`, if the gui item was found and if it could be
     * closed.
     */
    bool close(const QString& itemId) const;

    /**
     * @brief Returns the first item matched by the given id.
     * @param itemId The id of the gui item. Use `GtMdiItem::currentId` which
     * differs from the custom id that was used when opening the gui item using
     * `open`.
     * @return Gui item matching the given `itemId`. Null if no item was found.
     */
    GtMdiItem* get(const QString& itemId) const;

public slots:

    /**
     * @brief Attempts to open the GUI Item associated with the given class
     * name. If the GUI Item does not allow multiple instances and an instance
     * is already open, its pointer is returned instead - even if a custom id
     * was requested. The ID of the open item is not changed. May cause a gui
     * item to reopen to the given object `data`.
     * @param className Class name of the GUI Item to open
     * @param customId A custom id, which overrides the gui items id naming
     * rules. Gui items of the same class type that disallow multiple instances
     * with the same custom id will cause GTlab to open only a single instance.
     * The custom id will be name-mangled to only affect gui items of the same
     * class type and thus cannot be used for querying a gui item. Use
     * `GtMdiItem::currentId` instead.
     * @param data Data object to pass to the GUI Item. Not all GUI Items
     * require a valid data object.
     * @return The opened gui item. Null if opening failed.
     */
    GtMdiItem* open(const QString& className, const QString& customId,
                    GtObject* data = nullptr);

    /**
     * @brief Attempts to open the GUI Item associated with the given class
     * name. If the GUI Item does not allow multiple instances and an instance
     * is already open, its pointer is returned instead. May cause a gui
     * item to reopen to the given object `data`.
     * @param className Class name of the GUI Item to open
     * @param data Data object to pass to the GUI Item. Not all GUI Items
     * require a valid data object.
     * @return The opened gui item. Null if opening failed.
     */
    GtMdiItem* open(const QString& className, GtObject* data = nullptr);

protected:
    /**
     * @brief Sets the adapter responsible for laying out the gui items.
     * Accessed by friend classes.
     * @param adapter Adapter
     */
    void setAdapter(std::unique_ptr<GtGuiLayoutAdapter> adapter);

private:
    GtGuiLauncher();

    /// Returns whether the launcher's adapter is null
    bool isNull() const noexcept;

    /// Returns whether
    bool isNewItemAllowed(const GtMdiItem& guiItem) const;

    /// Replaces `GtMdiLauncher::open`
    GtMdiItem* legacyOpen(const QString& className, GtObject* data = nullptr,
                          const QString& customId = {});

    struct Impl;
    std::unique_ptr<Impl> impl;

    /// wrapper for impl for const-correct access
    GT_NO_DISCARD
    Impl* pimpl() noexcept;
    /// wrapper for impl for const-correct access
    GT_NO_DISCARD
    const Impl* pimpl() const noexcept;
};

#endif // GT_GUILAUNCHER_H
