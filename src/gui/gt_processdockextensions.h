/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GTPROCESSDOCKEXTENSIONS_H
#define GTPROCESSDOCKEXTENSIONS_H

#include "gt_gui_exports.h"
#include "gt_object.h"
#include "gt_objectuiaction.h"
#include "gt_propertymodel.h"

#include <QIcon>
#include <QList>
#include <QWidget>

#include <functional>
#include <optional>

class GtTask;
class GtTaskGroup;

/**
 * @brief An additional view contributed to the Process Dock by a GUI module.
 *
 * The Process Dock owns instances created by registered factories.
 */
class GT_GUI_EXPORT GtProcessDockPage : public QWidget
{
    Q_OBJECT

public:
    using QWidget::QWidget;
    /** Virtual destructor. */
    ~GtProcessDockPage() override = default;

    /**
     * @brief Returns the unique identifier for this page.
     *
     * The Process Dock stores this value in the page selector item data and
     * uses it to reject duplicate page registrations. It must be non-empty,
     * unique within the dock, and must not be "processes".
     */
    virtual QString pageId() const = 0;

    /** @brief Returns the user-visible title displayed in the page selector. */
    virtual QString title() const = 0;

    /**
     * @brief Returns the icon shown next to the page title.
     * @return The page icon, or an empty icon when no icon is needed.
     */
    virtual QIcon icon() const
    {
        return {};
    }

signals:
    /** Emit this signal to make the Process Dock select this page. */
    void activationRequested();

    /** Request selection of an inserted process element on the Processes page. */
    void processSelectionRequested(GtObject* component);
};

namespace gt::gui
{

using ProcessDockPageFactory = std::function<GtProcessDockPage*()>;

struct ProcessTaskChoice
{
    QString name;
    std::function<void()> create;
};

struct ProcessTaskChoices
{
    QString title;
    QList<ProcessTaskChoice> choices;
    QString category;
};

/** Supplies a group of task choices to the Add menu and the task wizard. */
GT_GUI_EXPORT void registerProcessTaskChoices(
    QObject* owner, QString title,
    std::function<QList<ProcessTaskChoice>(GtTaskGroup&)> choices,
    QString category = {});

/** Resolves the available choices for the active task group. */
GT_GUI_EXPORT QList<ProcessTaskChoices> processTaskChoices(GtTaskGroup* group);

/** Presentation for a runnable task that uses a module-owned interface.
 * The process tree presents the task as a leaf. The regular Properties Dock
 * edits the selected properties supplied by the module.
 */
struct ProcessTaskPresentation
{
    QString typeName;
    std::function<bool(const GtTask&)> matches;
    std::function<QList<GtPropertySelection>(GtTask&)> properties;
    std::function<void(GtTask&)> configure;
};

/** Register a task presentation before the Process Dock initializes. */
GT_GUI_EXPORT void registerProcessTaskPresentation(
    QObject* owner, ProcessTaskPresentation presentation);

/** Returns the first registered presentation that matches a task. */
GT_GUI_EXPORT std::optional<ProcessTaskPresentation>
processTaskPresentation(const GtObject* object);

/** Registers a factory for a Process Dock page.
     * @param owner QObject that owns the registration, usually the module
     * interface. Contributions are ignored after the owner is destroyed.
     */
GT_GUI_EXPORT void registerProcessDockPage(QObject* owner,
                                           ProcessDockPageFactory factory);

/** Registers an action in the Process Dock's Add menu.
     * @param owner QObject used as the parent for action callbacks, usually
     * the module interface. Contributions are ignored after it is destroyed.
     */
GT_GUI_EXPORT void registerProcessAddAction(QObject* owner,
                                            GtObjectUIAction action);

/** Registers an action in a process component's context menu.
     * @param owner QObject used as the parent for action callbacks, usually
     * the module interface. Contributions are ignored after it is destroyed.
     */
GT_GUI_EXPORT void registerProcessContextAction(QObject* owner,
                                                GtObjectUIAction action);

} // namespace gt::gui

#endif // GTPROCESSDOCKEXTENSIONS_H
