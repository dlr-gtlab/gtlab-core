/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprintdialogs.h"
#include "gt_blueprinttask.h"

#include "gt_processcomponent.h"
#include "gt_project.h"
#include "gt_propertytreeview.h"
#include "gt_task.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace gt::blueprints;

namespace
{
QDialogButtonBox*
dialogButtons(QDialog& dialog, QVBoxLayout& layout)
{
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                     &dialog);
    QObject::connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout.addWidget(box);
    return box;
}

}

bool
gt::blueprints::editInterface(Definition& definition, GtTask& task,
                              QWidget* parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Blueprint Interface"));
    dialog.resize(820, 540);
    QVBoxLayout layout(&dialog);
    auto* form = new QFormLayout;
    auto* name = new QLineEdit(definition.name, &dialog);
    form->addRow(QObject::tr("Blueprint name"), name);
    auto* category = new QLineEdit(definition.category, &dialog);
    category->setPlaceholderText(QObject::tr("e.g. Aerodynamics / Compressors"));
    form->addRow(QObject::tr("Category"), category);
    auto* description = new QPlainTextEdit(definition.description, &dialog);
    description->setMaximumHeight(4 * description->fontMetrics().lineSpacing());
    form->addRow(QObject::tr("Description"), description);
    layout.addLayout(form);

    auto* tree = new QTreeWidget(&dialog);
    tree->setHeaderLabels({QObject::tr("Task / property"), QObject::tr("Input name"),
                           QObject::tr("Description"), QObject::tr("Group")});
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    layout.addWidget(tree);

    QMap<QPair<QString, QString>, Input> existing;
    for (const auto& input : definition.inputs)
    {
        existing.insert({input.owner, input.reference}, input);
    }

    QList<QPair<QTreeWidgetItem*, Input>> rows;
    auto addComponent = [&](auto&& self, GtProcessComponent& component,
                            QTreeWidgetItem* parentItem) -> void {
        auto* item = parentItem ? new QTreeWidgetItem(parentItem)
                                : new QTreeWidgetItem(tree);
        item->setText(0, component.objectName());
        for (auto input : eligibleInputs(task, component))
        {
            const auto previous = existing.constFind({input.owner, input.reference});
            const auto propertyName = input.name;
            if (previous != existing.cend()) input = previous.value();
            auto* row = new QTreeWidgetItem(item);
            row->setFlags(row->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEditable);
            row->setText(0, propertyName);
            row->setText(1, input.name);
            row->setText(2, input.description);
            row->setText(3, input.group);
            row->setCheckState(0, previous == existing.cend() ? Qt::Unchecked : Qt::Checked);
            rows.append({row, std::move(input)});
        }
        for (auto* child : component.findDirectChildren<GtProcessComponent*>())
        {
            self(self, *child, item);
        }
    };
    addComponent(addComponent, task, nullptr);
    tree->expandAll();

    QObject::connect(dialogButtons(dialog, layout), &QDialogButtonBox::accepted,
                     &dialog, [&] {
        const auto newName = name->text().trimmed();
        if (newName.isEmpty())
        {
            QMessageBox::warning(&dialog, dialog.windowTitle(),
                                 QObject::tr("Enter a name for the blueprint."));
            return;
        }

        QList<Input> inputs;
        for (auto entry : rows)
        {
            auto* row = entry.first;
            if (row->checkState(0) != Qt::Checked) continue;

            auto& input = entry.second;
            input.name = row->text(1).trimmed();
            input.description = row->text(2);
            input.group = row->text(3).trimmed();
            if (input.name.isEmpty())
            {
                QMessageBox::warning(&dialog, dialog.windowTitle(),
                                     QObject::tr("Enter a name for each selected input."));
                return;
            }
            inputs.append(std::move(input));
        }
        definition.name = newName;
        definition.category = category->text().trimmed();
        definition.description = description->toPlainText().trimmed();
        definition.inputs = std::move(inputs);
        dialog.accept();
    });
    return dialog.exec() == QDialog::Accepted;
}

bool
gt::blueprints::configureInputs(BlueprintTask& task, GtProject& scope, const QString& title,
                                const QString& origin, QWidget* parent)
{
    QPointer<GtProject> project(&scope);
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.resize(650, 430);
    QVBoxLayout layout(&dialog);
    if (!origin.isEmpty())
    {
        auto* label = new QLabel(origin, &dialog);
        label->setTextFormat(Qt::PlainText);
        layout.addWidget(label);
    }

    auto* editor = new GtPropertyTreeView(&scope, &dialog);
    editor->setObject(&task, false);
    layout.addWidget(editor, 1);

    QObject::connect(dialogButtons(dialog, layout), &QDialogButtonBox::accepted,
                     &dialog, [&] {
        if (!project) return dialog.reject();
        QString error;
        if (!task.workflow(error, [&](const QString& uuid) { return project->getObjectByUuid(uuid); }))
        {
            QMessageBox::warning(&dialog, title, error);
            return;
        }
        dialog.accept();
    });
    return dialog.exec() == QDialog::Accepted;
}
