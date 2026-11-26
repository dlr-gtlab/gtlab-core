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
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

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
    QIcon icon() const override;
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
    void refresh(const QString& preferredId = {});
    void updateActions();
    void createTask(const QString& id, GtTaskGroup* group, bool editable);
    void renameItem(QTreeWidgetItem* item);
    void moveBlueprint(const QString& id, const QStringList& category);
    void editSelected();
    void deleteSelected();
    void importBlueprint();
    void exportSelected();
    void showError(const QString& message);

    QPointer<Catalog> m_catalog;
    QLineEdit* m_search;
    QTreeWidget* m_tree;
    QAction* m_rename;
    QLabel* m_status;
    QPushButton* m_instance;
    QPushButton* m_edit;
    QAction* m_editable;
    QAction* m_delete;
    QAction* m_export;
    QAction* m_import;
    QGroupBox* m_details;
    QTextBrowser* m_preview;
};
}

#endif
