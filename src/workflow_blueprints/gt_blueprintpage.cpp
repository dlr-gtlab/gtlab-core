/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprintpage.h"
#include "gt_blueprintdialogs.h"

#include "gt_application.h"
#include "gt_coredatamodel.h"
#include "gt_icons.h"
#include "gt_objectmemento.h"
#include "gt_processdata.h"
#include "gt_project.h"
#include "gt_task.h"
#include "gt_taskanalysis.h"
#include "gt_taskgroup.h"
#include "gt_utilities.h"

#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDrag>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QGroupBox>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>

using namespace gt::blueprints;

namespace
{
enum TreeRole
{
    BlueprintIdRole = Qt::UserRole,
    CategoryPathRole
};

class BlueprintTree : public QTreeWidget
{
public:
    using Move = std::function<void(const QString&, const QStringList&)>;

    BlueprintTree(QWidget* parent, Move move)
        : QTreeWidget(parent), m_move(std::move(move))
    {
        setDragDropMode(QAbstractItemView::InternalMove);
        // The whole category row is a target. Blueprints have no manual ordering.
        setDragDropOverwriteMode(true);
        setDropIndicatorShown(true);
    }

protected:
    QStringList mimeTypes() const override
    {
        return {QStringLiteral("application/x-gtlab-blueprint")};
    }

    void startDrag(Qt::DropActions) override
    {
        auto* item = currentItem();
        if (!item || !item->data(0, BlueprintIdRole).isValid()) return;

        // A project or catalog refresh invalidates the drag's source index.
        m_dragged = currentIndex();
        auto* drag = new QDrag(this);
        auto* mime = new QMimeData;
        mime->setData(mimeTypes().constFirst(), {});
        drag->setMimeData(mime);
        drag->setPixmap(item->icon(0).pixmap(iconSize()));
        drag->exec(Qt::MoveAction);
        m_dragged = QModelIndex{};
    }

    void dragEnterEvent(QDragEnterEvent* event) override
    {
        if (event->source() == this && m_dragged.isValid()) QTreeWidget::dragEnterEvent(event);
        else event->ignore();
    }

    void dragMoveEvent(QDragMoveEvent* event) override
    {
        QTreeWidget::dragMoveEvent(event);
        if (!categoryAt(event).isValid())
        {
            event->ignore();
            return;
        }
        event->setDropAction(Qt::MoveAction);
        event->accept();
    }

    void dropEvent(QDropEvent* event) override
    {
        const auto category = categoryAt(event);
        stopAutoScroll();
        setState(NoState);
        viewport()->update();
        if (!category.isValid())
        {
            event->ignore();
            return;
        }

        event->setDropAction(Qt::MoveAction);
        event->accept();
        m_move(m_dragged.data(BlueprintIdRole).toString(), category.toStringList());
    }

private:
    QVariant categoryAt(const QDropEvent* event) const
    {
        if (event->source() != this || !m_dragged.isValid() ||
            !(event->possibleActions() & Qt::MoveAction))
        {
            return {};
        }
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        const auto* target = itemAt(event->pos());
#else
        const auto* target = itemAt(event->position().toPoint());
#endif
        const auto category = target ? target->data(0, CategoryPathRole) : QVariant{};
        return category == m_dragged.parent().data(CategoryPathRole) ? QVariant{} : category;
    }

    Move m_move;
    QPersistentModelIndex m_dragged;
};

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
    : m_search(new QLineEdit(this)),
      m_tree(new BlueprintTree(this, [this](const QString& id, const QStringList& category) {
          moveBlueprint(id, category);
      })),
      m_rename(new QAction(tr("Rename"), m_tree)),
      m_status(new QLabel(this)),
      m_instance(new QPushButton(tr("Create Instance…"), this)),
      m_edit(new QPushButton(tr("Edit Interface…"), this)),
      m_editable(new QAction(tr("Create Editable Task…"), this)),
      m_delete(new QAction(tr("Delete Blueprint…"), this)),
      m_export(new QAction(tr("Export Blueprint…"), this)),
      m_import(new QAction(tr("Import Blueprint…"), this)),
      m_details(new QGroupBox(tr("Details"), this)),
      m_preview(new QTextBrowser(m_details))
{
    auto* library = new QWidget;
    auto* listLayout = new QVBoxLayout(library);
    listLayout->setContentsMargins(0, 0, 0, 0);
    m_search->setPlaceholderText(tr("Search blueprints…"));
    m_search->setAccessibleName(tr("Search blueprints"));
    m_search->setClearButtonEnabled(true);
    auto* searchAction = m_search->addAction(gt::gui::icon::search(), QLineEdit::LeadingPosition);
    connect(searchAction, &QAction::triggered, m_search, [this] { m_search->setFocus(); });
    listLayout->addWidget(m_search);

    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    listLayout->addWidget(m_status);
    listLayout->addWidget(m_tree, 1);

    auto* more = new QToolButton(library);
    more->setText(tr("More"));
    more->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(more);
    menu->addAction(m_editable);
    menu->addSeparator();
    menu->addAction(m_import);
    menu->addAction(m_export);
    menu->addSeparator();
    menu->addAction(m_delete);
    more->setMenu(menu);

    auto* actions = new QHBoxLayout;
    actions->addWidget(m_instance);
    actions->addWidget(m_edit);
    actions->addWidget(more);
    actions->addStretch();
    listLayout->addLayout(actions);

    auto* detailsLayout = new QVBoxLayout(m_details);
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setOpenLinks(false);
    detailsLayout->addWidget(m_preview);

    auto* splitter = new QSplitter(Qt::Vertical, this);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(library);
    splitter->addWidget(m_details);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 1);
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(splitter);

    m_tree->setHeaderHidden(true);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_rename->setShortcut(QKeySequence(Qt::Key_F2));
    m_rename->setShortcutContext(Qt::WidgetShortcut);
    m_tree->addAction(m_rename);
    connect(m_rename, &QAction::triggered, this, [this] {
        if (auto* item = m_tree->currentItem()) m_tree->editItem(item);
    });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
        auto* item = m_tree->itemAt(pos);
        if (!item) return;
        m_tree->setCurrentItem(item);
        if (!m_rename->isEnabled()) return;
        QMenu context(m_tree);
        context.addAction(m_rename);
        context.exec(m_tree->viewport()->mapToGlobal(pos));
    });
    connect(m_tree, &QTreeWidget::itemChanged, this, &Page::renameItem);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &Page::updateActions);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        if (item->data(0, BlueprintIdRole).isValid() && m_instance->isEnabled())
        {
            m_instance->click();
        }
    });
    connect(m_search, &QLineEdit::textChanged, this, [this] { refresh(); });
    connect(m_instance, &QPushButton::clicked, this, [this] {
        createTask(selectedDefinition(), currentGroup(), false);
    });
    connect(m_editable, &QAction::triggered, this, [this] {
        createTask(selectedDefinition(), currentGroup(), true);
    });
    connect(m_edit, &QPushButton::clicked, this, &Page::editSelected);
    connect(m_delete, &QAction::triggered, this, &Page::deleteSelected);
    connect(m_import, &QAction::triggered, this, &Page::importBlueprint);
    connect(m_export, &QAction::triggered, this, &Page::exportSelected);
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

QIcon
Page::icon() const
{
    return gt::gui::icon::fileDoc();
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
    const auto* item = m_tree->currentItem();
    return item ? item->data(0, BlueprintIdRole).toString() : QString{};
}

void
Page::watchProject(GtProject* project)
{
    if (m_catalog) disconnect(m_catalog, nullptr, this, nullptr);
    m_catalog = isCurrent(project) ? project->findDirectChild<Catalog*>() : nullptr;
    if (m_catalog)
    {
        connect(m_catalog, qOverload<GtObject*>(&GtObject::dataChanged),
                this, [this] { refresh(); });
        connect(m_catalog, qOverload<GtObject*, GtAbstractProperty*>(&GtObject::dataChanged),
                this, [this] { refresh(); });
        connect(m_catalog, &QObject::destroyed, this, [this] { refresh(); });
    }
    refresh();
}

void
Page::refresh(const QString& preferredId)
{
    const auto selection = preferredId.isEmpty() ? selectedDefinition() : preferredId;
    const auto* current = m_tree->currentItem();
    const auto categorySelection = current ? current->data(0, CategoryPathRole) : QVariant{};
    const QSignalBlocker blocker(m_tree);
    m_tree->clear();

    auto* data = catalog();
    m_search->setEnabled(data);
    if (!data)
    {
        m_status->setText(tr("Open a project to work with blueprints."));
        m_status->show();
        updateActions();
        return;
    }

    const auto query = m_search->text().trimmed();
    QHash<QString, QTreeWidgetItem*> categories;
    QTreeWidgetItem* selected = nullptr;
    QTreeWidgetItem* selectedCategory = nullptr;
    bool hasResults = false;
    const auto folderIcon = gt::gui::icon::folder();
    const auto blueprintIcon = icon();
    const auto definitions = data->definitions();
    auto* root = m_tree->invisibleRootItem();
    auto addFolder = [&](QTreeWidgetItem* parent, const QStringList& path,
                         const QString& label) {
        auto*& folder = categories[path.join(QLatin1Char('/'))];
        if (!folder)
        {
            folder = new QTreeWidgetItem(parent, {label});
            folder->setIcon(0, folderIcon);
            folder->setData(0, CategoryPathRole, path);
            auto flags = Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsDropEnabled;
            if (!path.isEmpty()) flags |= Qt::ItemIsEditable;
            else folder->setToolTip(0, tr("Drop a blueprint here to remove its category."));
            folder->setFlags(flags);
            if (categorySelection.isValid() && path == categorySelection.toStringList())
            {
                selectedCategory = folder;
            }
        }
        return folder;
    };
    const auto uncategorized = tr("Uncategorized");
    if (query.isEmpty() && !definitions.isEmpty()) addFolder(root, {}, uncategorized);
    for (const auto& definition : definitions)
    {
        const auto category = categoryPath(definition.category);
        const auto categoryLabel = category.isEmpty() ? uncategorized
                                                     : category.join(QStringLiteral(" / "));
        if (!query.isEmpty() &&
            !definition.name.contains(query, Qt::CaseInsensitive) &&
            !categoryLabel.contains(query, Qt::CaseInsensitive) &&
            !definition.description.contains(query, Qt::CaseInsensitive))
        {
            continue;
        }

        auto* parent = category.isEmpty() ? addFolder(root, {}, uncategorized) : root;
        QStringList path;
        for (const auto& part : category)
        {
            path.append(part);
            parent = addFolder(parent, path, part);
        }

        auto* item = new QTreeWidgetItem(parent, {definition.name});
        item->setIcon(0, blueprintIcon);
        item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled |
                       Qt::ItemIsDragEnabled | Qt::ItemIsEditable);
        item->setData(0, BlueprintIdRole, definition.id);
        hasResults = true;
        if (definition.id == selection) selected = item;
    }
    m_tree->sortItems(0, Qt::AscendingOrder);
    m_tree->expandAll();
    QTreeWidgetItemIterator first(m_tree, QTreeWidgetItemIterator::DragEnabled);
    if (!selected) selected = selectedCategory ? selectedCategory : *first;
    m_tree->setCurrentItem(selected);

    const auto unavailable = data->unavailableFiles();
    QStringList messages;
    if (!hasResults)
    {
        messages.append(query.isEmpty()
            ? tr("Create a blueprint from a task or import a blueprint file.")
            : tr("No matching blueprints."));
    }
    if (!unavailable.isEmpty())
    {
        messages.append(tr("Unavailable blueprint data: %1")
                            .arg(unavailable.join(QStringLiteral(", "))));
    }
    m_status->setText(messages.join(QLatin1Char('\n')));
    m_status->setVisible(!messages.isEmpty());
    updateActions();
}

void
Page::updateActions()
{
    const auto* data = catalog();
    const auto definition = data ? data->definition(selectedDefinition()) : std::nullopt;
    const bool selected = definition.has_value();
    const auto* item = m_tree->currentItem();
    m_rename->setEnabled(data && item && item->flags().testFlag(Qt::ItemIsEditable));
    m_instance->setEnabled(selected && data->canRecordOrigin());
    m_editable->setEnabled(selected);
    m_edit->setEnabled(selected);
    m_delete->setEnabled(selected);
    m_export->setEnabled(selected);
    m_import->setEnabled(data);
    m_details->setVisible(selected);
    if (!definition) return;

    QString html = QStringLiteral("<h3>%1</h3>").arg(definition->name.toHtmlEscaped());
    if (!definition->description.isEmpty())
    {
        html += QStringLiteral("<p>%1</p>").arg(
            definition->description.toHtmlEscaped().replace(QLatin1Char('\n'),
                                                            QStringLiteral("<br>")));
    }
    if (definition->inputs.isEmpty())
    {
        html += QStringLiteral("<p>%1</p>").arg(tr("This blueprint has no public inputs."));
    }
    else
    {
        html += QStringLiteral("<p><b>%1</b></p><ul>").arg(tr("Inputs"));
        for (const auto& input : definition->inputs)
        {
            html += QStringLiteral("<li><b>%1</b>").arg(input.name.toHtmlEscaped());
            if (!input.description.isEmpty())
            {
                html += QStringLiteral("<br>") + input.description.toHtmlEscaped();
            }
            html += QStringLiteral("</li>");
        }
        html += QStringLiteral("</ul>");
    }
    m_preview->setHtml(html);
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

QList<GtPropertySelection>
gt::blueprints::instanceProperties(GtTask& task)
{
    const auto origin = instanceOrigin(task);
    if (!origin) return {};

    QList<GtPropertySelection> rows;
    for (const auto& input : origin->inputs)
    {
        auto* owner = task.getObjectByUuid(input.owner);
        auto* property = resolve(task, input);
        if (!owner || !property) continue;

        rows.append(GtPropertySelection{
            owner, property, input.name, input.description, input.group,
            [guarded = QPointer<GtTask>(&task), input] {
                return guarded && guarded->isReady() && isEligible(*guarded, input);
            }});
    }
    return rows;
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
                          captured->toMemento().toByteArray(), {}, {}, {}};
    if (!editInterface(definition, *captured, this) || !isCurrent(project) ||
        !data || data != catalog())
    {
        return;
    }

    {
        auto command = gtApp->makeCommand(project, tr("Create blueprint"));
        data->put(definition);
    }
    {
        const QSignalBlocker blocker(m_search);
        m_search->clear();
    }
    refresh(definition.id);
    emit activationRequested();
}

QList<gt::gui::ProcessTaskChoice>
Page::taskChoices(GtTaskGroup& group)
{
    const auto* data = catalog();
    if (!data || !data->canRecordOrigin() || &group != currentGroup()) return {};

    QPointer<GtTaskGroup> target(&group);
    auto definitions = data->definitions();
    std::stable_sort(definitions.begin(), definitions.end(),
        [](const Definition& first, const Definition& second) {
            return QString::localeAwareCompare(first.name, second.name) < 0;
        });

    QList<gt::gui::ProcessTaskChoice> options;
    for (const auto& definition : definitions)
    {
        auto name = definition.name;
        if (std::count_if(definitions.cbegin(), definitions.cend(), [&](const Definition& item) {
                return item.name == definition.name;
            }) > 1)
        {
            name += QStringLiteral(" (%1)").arg(definition.id);
        }
        options.append(gt::gui::ProcessTaskChoice{std::move(name),
            [page = QPointer<Page>(this), target, id = definition.id] {
                if (page && target) page->createTask(id, target, false);
            }});
    }

    return options;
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
Page::renameItem(QTreeWidgetItem* item)
{
    QPointer<Catalog> data(catalog());
    if (!data || !item || !item->flags().testFlag(Qt::ItemIsEditable)) return;

    const auto id = item->data(0, BlueprintIdRole).toString();
    const auto category = item->data(0, CategoryPathRole).toStringList();
    const auto name = item->text(0).trimmed();
    // Keep the tree item alive until the inline editor has committed its value.
    if (!category.isEmpty())
    {
        if (item->text(0) == category.constLast()) return;

        QTimer::singleShot(0, this, [this, data, category, name] {
            if (!data || data != catalog()) return;

            QString error;
            auto command = gtApp->makeCommand(gtApp->currentProject(), tr("Rename blueprint category"));
            const auto changed = data->renameCategory(category, name, error);
            command.finalize();
            if (!changed)
            {
                refresh();
                if (!error.isEmpty()) showError(error);
                return;
            }

            auto target = category;
            target.last() = name;
            for (QTreeWidgetItemIterator item(m_tree); *item; ++item)
            {
                if ((*item)->data(0, CategoryPathRole).toStringList() != target) continue;
                m_tree->setCurrentItem(*item);
                break;
            }
        });
        return;
    }

    const auto definition = data->definition(id);
    if (!definition || item->text(0) == definition->name) return;

    QTimer::singleShot(0, this, [this, data, id, name] {
        if (!data || data != catalog()) return;
        auto current = data->definition(id);
        if (current && !name.isEmpty() && name != current->name)
        {
            current->name = name;
            current->revision = newId();
            auto command = gtApp->makeCommand(gtApp->currentProject(), tr("Rename blueprint"));
            data->put(*current);
        }
        else
        {
            refresh();
        }
    });
}

void
Page::moveBlueprint(const QString& id, const QStringList& category)
{
    auto* data = catalog();
    if (!data) return;

    auto command = gtApp->makeCommand(gtApp->currentProject(), tr("Move blueprint"));
    data->moveBlueprint(id, category);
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
