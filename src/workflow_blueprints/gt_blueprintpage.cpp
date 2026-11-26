/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprintpage.h"
#include "gt_blueprintdialogs.h"

#include "gt_application.h"
#include "gt_coredatamodel.h"
#include "gt_objectlinkproperty.h"
#include "gt_objectmemento.h"
#include "gt_processdata.h"
#include "gt_project.h"
#include "gt_task.h"
#include "gt_taskanalysis.h"
#include "gt_taskgroup.h"
#include "gt_utilities.h"

#include <QFile>
#include <QFileDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace gt::blueprints;

namespace
{
bool
isCurrent(const GtProject* project)
{
    return project && project == gtApp->currentProject() && project->isOpen();
}
}

std::optional<Origin>
gt::blueprints::instanceOrigin(const GtTask& task)
{
    auto* project = task.findParent<GtProject*>();
    if (!project) return std::nullopt;

    auto* data = project->findDirectChild<Catalog*>();
    return data ? data->origin(task.uuid()) : std::nullopt;
}

Page::Page()
    : m_list(new QListWidget(this)),
      m_status(new QLabel(this)),
      m_instance(new QPushButton(tr("Create Instance…"), this)),
      m_editable(new QPushButton(tr("Create Editable Task…"), this)),
      m_edit(new QPushButton(tr("Edit Interface…"), this)),
      m_delete(new QPushButton(tr("Delete Blueprint…"), this)),
      m_export(new QPushButton(tr("Export Blueprint…"), this)),
      m_import(new QPushButton(tr("Import Blueprint…"), this))
{
    auto* layout = new QVBoxLayout(this);
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    layout->addWidget(m_status);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_instance);
    layout->addWidget(m_editable);
    layout->addWidget(m_edit);
    auto* files = new QHBoxLayout;
    files->addWidget(m_import);
    files->addWidget(m_export);
    layout->addLayout(files);
    layout->addWidget(m_delete);

    connect(m_list, &QListWidget::currentItemChanged, this, &Page::updateActions);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this] {
        if (m_instance->isEnabled()) m_instance->click();
    });
    connect(m_instance, &QPushButton::clicked, this, [this] {
        createTask(selectedDefinition(), currentGroup(), false);
    });
    connect(m_editable, &QPushButton::clicked, this, [this] {
        createTask(selectedDefinition(), currentGroup(), true);
    });
    connect(m_edit, &QPushButton::clicked, this, &Page::editSelected);
    connect(m_delete, &QPushButton::clicked, this, &Page::deleteSelected);
    connect(m_import, &QPushButton::clicked, this, &Page::importBlueprint);
    connect(m_export, &QPushButton::clicked, this, &Page::exportSelected);
    connect(gtApp, &GtCoreApplication::currentProjectChanged, this, &Page::watchProject);
    watchProject(gtApp->currentProject());
}

QString
Page::pageId() const
{
    return QStringLiteral("workflow-blueprints");
}

QString
Page::title() const
{
    return tr("Blueprints");
}

Catalog*
Page::catalog() const
{
    return isCurrent(gtApp->currentProject()) ? m_catalog.data() : nullptr;
}

GtTaskGroup*
Page::currentGroup() const
{
    auto* project = gtApp->currentProject();
    return isCurrent(project) && project->processData()
               ? project->processData()->taskGroup()
               : nullptr;
}

QString
Page::selectedDefinition() const
{
    const auto* item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString{};
}

void
Page::watchProject(GtProject* project)
{
    if (m_catalog) disconnect(m_catalog, nullptr, this, nullptr);
    m_catalog = isCurrent(project) ? project->findDirectChild<Catalog*>() : nullptr;
    if (m_catalog)
    {
        connect(m_catalog, qOverload<GtObject*>(&GtObject::dataChanged),
                this, &Page::refresh);
        connect(m_catalog, qOverload<GtObject*, GtAbstractProperty*>(&GtObject::dataChanged),
                this, &Page::refresh);
        connect(m_catalog, &QObject::destroyed, this, &Page::refresh);
    }
    refresh();
}

void
Page::refresh()
{
    const auto selection = selectedDefinition();
    m_list->clear();

    auto* data = catalog();
    if (!data)
    {
        m_status->setText(tr("Open a project to work with blueprints."));
        m_status->show();
        updateActions();
        return;
    }

    const auto unavailable = data->unavailableFiles();
    m_status->setText(unavailable.isEmpty()
        ? tr("Create a blueprint from a task or import a blueprint file.")
        : tr("Unavailable blueprint data: %1").arg(unavailable.join(QStringLiteral(", "))));

    for (const auto& definition : data->definitions())
    {
        auto* item = new QListWidgetItem(definition.name, m_list);
        item->setData(Qt::UserRole, definition.id);
        if (definition.id == selection) m_list->setCurrentItem(item);
    }
    m_list->sortItems();
    if (!m_list->currentItem() && m_list->count()) m_list->setCurrentRow(0);
    m_status->setVisible(m_list->count() == 0 || !unavailable.isEmpty());
    updateActions();
}

void
Page::updateActions()
{
    const auto* data = catalog();
    const bool selected = data && !selectedDefinition().isEmpty();
    m_instance->setEnabled(selected && data->canRecordOrigin());
    m_editable->setEnabled(selected);
    m_edit->setEnabled(selected);
    m_delete->setEnabled(selected);
    m_export->setEnabled(selected);
    m_import->setEnabled(data);
}

void
Page::showError(const QString& message)
{
    QMessageBox::warning(this, title(), message);
}

bool
Page::canCreateFrom(GtTask* source) const
{
    return catalog() && source && source->isReady() &&
           source->findParent<GtProject*>() == gtApp->currentProject() &&
           !instanceOrigin(*source);
}

bool
Page::canConfigure(GtTask* task) const
{
    return catalog() && task && task->isReady() &&
           task->findParent<GtProject*>() == gtApp->currentProject() &&
           instanceOrigin(*task).has_value();
}

QWidget*
Page::createInstanceProperties(GtTask& task, QWidget* parent)
{
    auto* panel = new QWidget(parent);
    auto* layout = new QVBoxLayout(panel);
    const auto origin = instanceOrigin(task);
    if (!origin) return panel;

    auto* source = new QLabel(tr("Blueprint: %1").arg(origin->name), panel);
    source->setTextFormat(Qt::PlainText);
    layout->addWidget(source);
    auto* configureButton = new QPushButton(tr("Configure Blueprint Inputs…"), panel);
    configureButton->setEnabled(canConfigure(&task));
    QPointer<GtTask> guarded(&task);
    connect(configureButton, &QPushButton::clicked, this, [this, guarded] {
        if (guarded) configure(guarded);
    });
    connect(&task, &GtTask::stateChanged, configureButton,
            [this, guarded, configureButton] {
        configureButton->setEnabled(guarded && canConfigure(guarded));
    });
    layout->addWidget(configureButton);

    auto* scroll = new QScrollArea(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameStyle(QFrame::NoFrame);
    auto* content = new QWidget;
    auto* inputs = new QVBoxLayout(content);
    auto* ungrouped = new QFormLayout;
    inputs->addLayout(ungrouped);
    QMap<QString, QFormLayout*> groups;

    if (origin->inputs.isEmpty())
    {
        inputs->addWidget(new QLabel(tr("This blueprint has no public inputs."), content));
    }
    for (const auto& input : origin->inputs)
    {
        auto* form = ungrouped;
        if (!input.group.isEmpty())
        {
            form = groups.value(input.group);
            if (!form)
            {
                auto* group = new QGroupBox(input.group, content);
                form = new QFormLayout(group);
                groups.insert(input.group, form);
                inputs->addWidget(group);
            }
        }

        auto* label = new QLabel(input.name, content);
        auto* value = new QLabel(content);
        label->setTextFormat(Qt::PlainText);
        label->setToolTip(input.description);
        value->setTextFormat(Qt::PlainText);
        value->setWordWrap(true);
        form->addRow(label, value);

        auto refreshValue = [guarded, input, value] {
            if (!guarded) return;
            const auto* property = resolve(*guarded, input);
            if (!property)
            {
                value->setText(tr("Unavailable"));
            }
            else if (!property->isActive())
            {
                value->setText(tr("Inactive"));
            }
            else if (const auto* link = qobject_cast<const GtObjectLinkProperty*>(property))
            {
                const auto* target = link->linkedObject(guarded->findParent<GtProject*>());
                value->setText(target ? target->objectName() : tr("Not set"));
            }
            else
            {
                value->setText(property->valueToVariant().toString());
            }
        };
        refreshValue();
        auto* owner = task.getObjectByUuid(input.owner);
        if (owner)
        {
            connect(owner, qOverload<GtObject*>(&GtObject::dataChanged),
                    value, refreshValue);
            connect(owner, qOverload<GtObject*, GtAbstractProperty*>(&GtObject::dataChanged),
                    value, refreshValue);
        }
    }

    inputs->addStretch();
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);
    return panel;
}

void
Page::inspect(GtTask* task)
{
    if (!task || !instanceOrigin(*task)) return;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Blueprint Workflow"));
    dialog.resize(600, 380);
    QVBoxLayout layout(&dialog);
    auto* tree = new QTreeWidget(&dialog);
    tree->setHeaderLabels({tr("Process element"), tr("Type")});
    layout.addWidget(tree);
    auto append = [&](auto&& self, GtProcessComponent& component,
                      QTreeWidgetItem* parent) -> void {
        auto* row = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
        row->setText(0, component.objectName());
        row->setText(1, QString::fromLatin1(component.metaObject()->className()));
        for (auto* child : component.findDirectChildren<GtProcessComponent*>())
        {
            self(self, *child, row);
        }
    };
    append(append, *task, nullptr);
    tree->expandAll();
    tree->resizeColumnToContents(0);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout.addWidget(buttons);
    dialog.exec();
}

bool
Page::hasDefinitions() const
{
    const auto* data = catalog();
    return data && data->canRecordOrigin() && !data->definitions().isEmpty();
}

void
Page::createFromTask(GtTask* source)
{
    if (!canCreateFrom(source)) return;
    QPointer<GtTask> task(source);
    QPointer<GtProject> project(gtApp->currentProject());
    QPointer<Catalog> data(catalog());

    const auto connections = gt::utils::process::analyzePropertyConnectionsRelationship(*task);
    if (connections && !connections->external.isEmpty() &&
        QMessageBox::question(this, tr("Create Blueprint"),
                              tr("Connections to elements outside this task will be omitted. Continue?"))
            != QMessageBox::Yes)
    {
        return;
    }
    if (!task || !data || !project || !canCreateFrom(task) || data != catalog()) return;

    QString error;
    auto captured = capture(*task, error);
    if (!captured) return showError(error);

    Definition definition{newId(), newId(), task->objectName(),
                          captured->toMemento().toByteArray(), {}};
    if (!editInterface(definition, *captured, this) || !isCurrent(project) ||
        !data || data != catalog())
    {
        return;
    }

    {
        auto command = gtApp->makeCommand(project, tr("Create blueprint"));
        data->put(definition);
    }
    refresh();
    for (int row = 0; row < m_list->count(); ++row)
    {
        if (m_list->item(row)->data(Qt::UserRole) == definition.id)
        {
            m_list->setCurrentRow(row);
            break;
        }
    }
    emit activationRequested();
}

void
Page::chooseBlueprint(GtTaskGroup* group)
{
    if (!group || group != currentGroup() || !hasDefinitions()) return;

    QPointer<GtTaskGroup> target(group);
    const auto definitions = catalog()->definitions();
    QStringList options;
    for (const auto& definition : definitions)
    {
        auto name = definition.name;
        if (std::count_if(definitions.cbegin(), definitions.cend(), [&](const Definition& item) {
                return item.name == definition.name;
            }) > 1)
        {
            name += QStringLiteral(" (%1)").arg(definition.id);
        }
        options.append(name);
    }

    bool accepted = false;
    const auto selected = QInputDialog::getItem(this, title(), tr("Blueprint"),
                                                options, 0, false, &accepted);
    const auto index = options.indexOf(selected);
    if (accepted && target && index >= 0)
    {
        createTask(definitions.at(index).id, target, false);
    }
}

void
Page::createTask(const QString& id, GtTaskGroup* group, bool editable)
{
    auto* data = catalog();
    if (!data || !group || group != currentGroup()) return;
    if (!editable && !data->canRecordOrigin())
    {
        return showError(tr("The file recording blueprint origins is unavailable."));
    }
    const auto definition = data->definition(id);
    if (!definition) return;

    QPointer<GtTaskGroup> target(group);
    QPointer<GtProject> project(gtApp->currentProject());
    QPointer<Catalog> guardedData(data);
    QString error;
    QList<Input> inputs;
    auto task = instantiate(*definition, inputs, error);
    if (!task) return showError(error);
    if (!editable && !configureInputs(*task, inputs, *project,
                                     tr("Create Instance from %1").arg(definition->name), {}, this))
    {
        return;
    }

    if (!target || !isCurrent(project) || target != currentGroup() ||
        !guardedData || guardedData != catalog())
    {
        return;
    }

    task->setObjectName(gt::makeUniqueName(task->objectName(), target));
    const auto uuid = task->uuid();
    QModelIndex index;
    {
        auto command = gtApp->makeCommand(project,
                                          editable ? tr("Create editable task")
                                                   : tr("Create blueprint instance"));
        if (!editable)
        {
            guardedData->recordOrigin(uuid, {definition->id, definition->revision,
                                              definition->name, inputs});
        }
        index = gtDataModel->appendChild(std::move(task), target);
        if (!index.isValid() && !editable) guardedData->removeOrigin(uuid);
    }
    if (!index.isValid()) return showError(tr("Could not insert the task."));
    if (auto* inserted = target->getObjectByUuid(uuid))
    {
        emit processSelectionRequested(inserted);
    }
}

void
Page::configure(GtTask* task)
{
    if (!canConfigure(task)) return;
    QPointer<GtTask> guardedTask(task);
    QPointer<GtProject> project(gtApp->currentProject());
    const auto origin = catalog()->origin(task->uuid());
    auto staged = gt::unique_qobject_cast<GtTask>(std::unique_ptr<GtObject>(task->clone()));
    if (!staged) return showError(tr("Could not prepare the task for configuration."));

    const auto message = catalog()->definition(origin->definition)
        ? tr("Blueprint: %1").arg(origin->name)
        : tr("Blueprint: %1 (definition missing from project)").arg(origin->name);
    if (!configureInputs(*staged, origin->inputs, *project,
                         tr("Configure Blueprint Inputs"), message, this) ||
        !isCurrent(project) || !guardedTask || !canConfigure(guardedTask))
    {
        return;
    }

    auto* root = gt::utils::process::findRootTask(guardedTask);
    for (const auto& input : origin->inputs)
    {
        if (!root || !isEligible(*root, input))
        {
            return showError(tr("Input %1 is no longer editable.").arg(input.name));
        }
    }

    const auto before = guardedTask->toMemento();
    auto command = gtApp->makeCommand(guardedTask, tr("Configure blueprint inputs"));
    for (const auto& input : origin->inputs)
    {
        auto* destination = resolve(*guardedTask, input);
        auto* value = resolve(*staged, input);
        if (!destination || !value ||
            (destination->valueToVariant() != value->valueToVariant() &&
             !destination->setValueFromVariant(value->valueToVariant(), {})))
        {
            guardedTask->fromMemento(before);
            command.finalize();
            return showError(tr("Could not set input %1.").arg(input.name));
        }
        if (destination->isOptional()) destination->setActive(value->isActive());
    }
}

void
Page::editSelected()
{
    QPointer<Catalog> data(catalog());
    if (!data) return;
    auto definition = data->definition(selectedDefinition());
    if (!definition) return;

    QString error;
    auto task = restore(*definition, error);
    if (!task) return showError(error);

    const auto before = writeDefinition(*definition);
    if (!editInterface(*definition, *task, this) || !data || data != catalog() ||
        writeDefinition(*definition) == before)
    {
        return;
    }

    definition->revision = newId();
    auto command = gtApp->makeCommand(gtApp->currentProject(), tr("Edit blueprint interface"));
    data->put(*definition);
}

void
Page::deleteSelected()
{
    QPointer<Catalog> data(catalog());
    if (!data) return;
    const auto definition = data->definition(selectedDefinition());
    if (!definition) return;

    if (QMessageBox::question(this, tr("Delete Blueprint"),
                              tr("Delete %1 from this project?").arg(definition->name))
            != QMessageBox::Yes || !data || data != catalog())
    {
        return;
    }

    auto command = gtApp->makeCommand(gtApp->currentProject(), tr("Delete blueprint"));
    data->remove(definition->id);
}

void
Page::importBlueprint()
{
    QPointer<Catalog> data(catalog());
    if (!data) return;

    const auto path = QFileDialog::getOpenFileName(this, tr("Import Blueprint"), {},
                                                  tr("Blueprint files (*.gtblueprint)"));
    if (path.isEmpty() || !data || data != catalog()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return showError(file.errorString());

    QString error;
    auto definition = readDefinition(file.readAll(), error);
    if (!definition) return showError(error);
    definition = portable(*definition, error);
    if (!definition) return showError(error);

    if (data->definition(definition->id) ||
        data->unavailableFiles().contains(definition->id + QStringLiteral(".gtblueprint")))
    {
        QMessageBox confirm(QMessageBox::Question, tr("Import Blueprint"),
                            tr("This blueprint ID already exists in the project."),
                            QMessageBox::Cancel, this);
        auto* copy = confirm.addButton(tr("Import as Copy"), QMessageBox::AcceptRole);
        confirm.exec();
        if (confirm.clickedButton() != copy || !data || data != catalog()) return;
        definition->id = newId();
        definition->revision = newId();
    }

    auto command = gtApp->makeCommand(gtApp->currentProject(), tr("Import blueprint"));
    data->put(*definition);
}

void
Page::exportSelected()
{
    const auto* data = catalog();
    if (!data) return;
    const auto definition = data->definition(selectedDefinition());
    if (!definition) return;

    QString error;
    const auto exported = portable(*definition, error);
    if (!exported) return showError(error);

    QFileDialog dialog(this, tr("Export Blueprint"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setNameFilter(tr("Blueprint files (*.gtblueprint)"));
    dialog.setDefaultSuffix(QStringLiteral("gtblueprint"));
    dialog.selectFile(definition->id + QStringLiteral(".gtblueprint"));
    if (dialog.exec() != QDialog::Accepted) return;

    if (!writeFile(dialog.selectedFiles().constFirst(), writeDefinition(*exported), error))
    {
        showError(error);
    }
}
