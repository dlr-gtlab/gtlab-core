/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_BLUEPRINTPAGE_H
#define GT_BLUEPRINTPAGE_H

#include "gt_blueprintcatalog.h"

#include "gt_processdockextensions.h"

#include <QPointer>

class GtProject;
class GtTaskGroup;
class QAction;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;

namespace gt::blueprints
{
std::optional<Origin> instanceOrigin(const GtTask& task);
QList<GtPropertySelection> instanceProperties(GtTask& task);

class Page : public GtProcessDockPage
{
    Q_OBJECT

public:
    Page();

    QString pageId() const override;
    QString title() const override;
    bool canCreateFrom(GtTask* source) const;
    bool canConfigure(GtTask* task) const;
    void createFromTask(GtTask* source);
    QList<gt::gui::ProcessTaskChoice> taskChoices(GtTaskGroup& group);
    void configure(GtTask* task);
    void inspect(GtTask* task);

private:
    Catalog* catalog() const;
    GtTaskGroup* currentGroup() const;
    QString selectedDefinition() const;
    void watchProject(GtProject* project);
    void refresh();
    void updateActions();
    void createTask(const QString& id, GtTaskGroup* group, bool editable);
    void renameItem(QListWidgetItem* item);
    void editSelected();
    void deleteSelected();
    void importBlueprint();
    void exportSelected();
    void showError(const QString& message);

    QPointer<Catalog> m_catalog;
    QListWidget* m_list;
    QAction* m_rename;
    QLabel* m_status;
    QPushButton* m_instance;
    QPushButton* m_editable;
    QPushButton* m_edit;
    QPushButton* m_delete;
    QPushButton* m_export;
    QPushButton* m_import;
};
}

#endif
