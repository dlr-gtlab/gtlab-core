/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprintdialogs.h"

#include "gt_objectlinkproperty.h"
#include "gt_processcomponent.h"
#include "gt_project.h"
#include "gt_propertytreeview.h"
#include "gt_task.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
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

QString
validateInputs(GtTask& task, const QList<Input>& inputs, GtProject& scope)
{
    for (const auto& input : inputs)
    {
        auto* property = resolve(task, input);
        if (!property || !isEligible(task, input))
        {
            return QObject::tr("Input %1 is no longer editable.").arg(input.name);
        }
        if (!property->isActive()) continue;

        if (auto* link = qobject_cast<GtObjectLinkProperty*>(property))
        {
            const auto uuid = link->linkedObjectUUID();
            if (uuid.isEmpty() && property->isOptional()) continue;
            auto* target = task.getObjectByUuid(uuid);
            if (!target) target = scope.getObjectByUuid(uuid);
            if (!target || !link->isAllowed(QString::fromLatin1(target->metaObject()->className())))
            {
                return QObject::tr("Select a valid object for %1.").arg(input.name);
            }
        }
        if (!property->isValid())
        {
            return QObject::tr("Enter a valid value for %1.").arg(input.name);
        }
    }
    return {};
}
}

bool
gt::blueprints::editInterface(Definition& definition, GtTask& task,
                              QWidget* parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Blueprint Interface"));
    dialog.resize(820, 480);
    QVBoxLayout layout(&dialog);
    auto* form = new QFormLayout;
    auto* name = new QLineEdit(definition.name, &dialog);
    form->addRow(QObject::tr("Blueprint name"), name);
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
        definition.inputs = std::move(inputs);
        dialog.accept();
    });
    return dialog.exec() == QDialog::Accepted;
}

bool
gt::blueprints::configureInputs(GtTask& task, const QList<Input>& inputs,
                                GtProject& scope, const QString& title,
                                const QString& origin, QWidget* parent)
{
    QPointer<GtProject> project(&scope);
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.resize(650, 430);
    QVBoxLayout layout(&dialog);
    if (!origin.isEmpty()) layout.addWidget(new QLabel(origin, &dialog));

    auto* scroll = new QScrollArea(&dialog);
    auto* content = new QWidget;
    auto* fields = new QVBoxLayout(content);
    QMap<QString, QVBoxLayout*> groups;
    if (inputs.isEmpty())
    {
        fields->addWidget(new QLabel(QObject::tr("This blueprint has no public inputs."),
                                     content));
    }

    for (const auto& input : inputs)
    {
        auto* owner = task.getObjectByUuid(input.owner);
        auto* property = resolve(task, input);
        if (!owner || !property || !isEligible(task, input))
        {
            QMessageBox::warning(parent, title,
                                 QObject::tr("Input %1 is no longer editable.").arg(input.name));
            return false;
        }

        auto* target = fields;
        if (!input.group.isEmpty())
        {
            auto* groupLayout = groups.value(input.group);
            if (!groupLayout)
            {
                auto* group = new QGroupBox(input.group, content);
                groupLayout = new QVBoxLayout(group);
                groups.insert(input.group, groupLayout);
                fields->addWidget(group);
            }
            target = groupLayout;
        }

        auto* label = new QLabel(input.name, content);
        label->setTextFormat(Qt::PlainText);
        label->setToolTip(input.description);
        target->addWidget(label);
        if (!input.description.isEmpty())
        {
            auto* description = new QLabel(input.description, content);
            description->setTextFormat(Qt::PlainText);
            description->setWordWrap(true);
            target->addWidget(description);
        }

        auto* editor = new GtPropertyTreeView(&scope, content);
        editor->setProperty(owner, property);
        editor->setHeaderHidden(true);
        editor->setMinimumHeight(65);
        editor->setMaximumHeight(95);
        target->addWidget(editor);
    }

    fields->addStretch();
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    layout.addWidget(scroll);
    QObject::connect(dialogButtons(dialog, layout), &QDialogButtonBox::accepted,
                     &dialog, [&] {
        if (!project) return dialog.reject();
        const auto error = validateInputs(task, inputs, *project);
        if (!error.isEmpty())
        {
            QMessageBox::warning(&dialog, title, error);
            return;
        }
        dialog.accept();
    });
    return dialog.exec() == QDialog::Accepted;
}
