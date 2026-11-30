/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprintpage.h"
#include "gt_blueprintdescription.h"
#include "gt_blueprintdialogs.h"
#include "gt_blueprinticons.h"
#include "gt_blueprinttask.h"

#include "gt_application.h"
#include "gt_coredatamodel.h"
#include "gt_icons.h"
#include "gt_objectlinkproperty.h"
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
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFontInfo>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocumentFragment>
#include <QTextImageFormat>
#include <QTextTable>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QUrl>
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

QString
inputType(const GtAbstractProperty* property)
{
    if (!property) return {};
    if (qobject_cast<const GtObjectLinkProperty*>(property))
    {
        return Page::tr("Object link");
    }

    const auto unit = property->siUnit();
    if (!unit.isEmpty() && unit != QLatin1String("-")) return unit;

    switch (property->valueToVariant().userType())
    {
    case QMetaType::Bool: return Page::tr("Boolean");
    case QMetaType::Int: return Page::tr("Integer");
    case QMetaType::Double: return Page::tr("Number");
    case QMetaType::QString: return Page::tr("Text");
    default: return {};
    }
}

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
      m_preview(new DescriptionBrowser(this))
{
    auto* library = new QWidget(this);
    auto* listLayout = new QVBoxLayout(library);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->setSpacing(6);
    m_search->setObjectName(QStringLiteral("blueprintSearch"));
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

    auto* footer = new QFrame(this);
    footer->setObjectName(QStringLiteral("blueprintFooter"));
    auto* more = new QToolButton(footer);
    more->setObjectName(QStringLiteral("blueprintMore"));
    more->setText(QStringLiteral("⋯"));
    more->setAccessibleName(tr("More actions"));
    more->setToolTip(tr("More actions"));
    more->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(more);
    menu->addAction(m_editable);
    menu->addSeparator();
    menu->addAction(m_import);
    menu->addAction(m_export);
    menu->addSeparator();
    menu->addAction(m_delete);
    more->setMenu(menu);

    m_instance->setObjectName(QStringLiteral("blueprintCreate"));
    m_edit->setObjectName(QStringLiteral("blueprintEdit"));
    auto* actions = new QHBoxLayout(footer);
    actions->setContentsMargins(12, 8, 12, 8);
    actions->setSpacing(6);
    actions->addWidget(m_instance);
    actions->addStretch();
    actions->addWidget(m_edit);
    actions->addWidget(more);

    m_preview->setAccessibleName(tr("Blueprint details"));
    auto previewFont = m_preview->font();
    previewFont.setPointSizeF(QFontInfo(previewFont).pointSizeF() + 1);
    m_preview->setFont(previewFont);
    m_preview->document()->setDocumentMargin(0);

    auto* body = new QFrame(this);
    body->setObjectName(QStringLiteral("blueprintBody"));
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(12, 10, 12, 10);
    auto* splitter = new QSplitter(Qt::Vertical, body);
    splitter->setObjectName(QStringLiteral("blueprintSplitter"));
    splitter->setHandleWidth(12);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(library);
    splitter->addWidget(m_preview);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({128, 300});
    bodyLayout->addWidget(splitter);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(body, 1);
    layout->addWidget(footer);

    m_tree->setObjectName(QStringLiteral("blueprintTree"));
    m_tree->setFrameShape(QFrame::NoFrame);
    m_tree->setHeaderHidden(true);
    m_tree->setIndentation(19);
    m_tree->setIconSize(QSize(15, 15));
    m_tree->setUniformRowHeights(true);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    updateColors();
    setStyleSheet(QStringLiteral(R"(
        QFrame#blueprintBody { background: palette(base); }
        QFrame#blueprintFooter { border-top: 1px solid palette(midlight); }
        QLineEdit#blueprintSearch {
            padding: 5px 6px;
            border: 1px solid palette(mid);
            border-radius: 4px;
        }
        QLineEdit#blueprintSearch:focus { border-color: palette(highlight); }
        QTreeWidget#blueprintTree::item { min-height: 23px; }
        QSplitter#blueprintSplitter::handle {
            border-top: 1px solid palette(midlight);
            margin-top: 4px;
        }
        QPushButton#blueprintCreate, QPushButton#blueprintEdit, QToolButton#blueprintMore {
            padding: 5px 8px;
            border: 1px solid palette(mid);
            border-radius: 4px;
            background: palette(base);
        }
        QPushButton#blueprintEdit:focus, QToolButton#blueprintMore:focus {
            border-color: palette(text);
        }
        QPushButton#blueprintEdit:hover:enabled, QToolButton#blueprintMore:hover {
            background: palette(alternate-base);
        }
        QToolButton#blueprintMore::menu-indicator { image: none; width: 0; }
    )"));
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

void
Page::changeEvent(QEvent* event)
{
    GtProcessDockPage::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
    {
        updateColors();
        updateActions();
    }
}

void
Page::updateColors()
{
    const auto theme = palette();
    const auto accent = theme.highlight().color();
    const auto base = theme.base().color();
    constexpr auto tint = 0.18;

    const auto selection = QColor::fromRgbF((1 - tint) * base.redF() + tint * accent.redF(),
                                           (1 - tint) * base.greenF() + tint * accent.greenF(),
                                           (1 - tint) * base.blueF() + tint * accent.blueF());
    m_tree->setStyleSheet(QStringLiteral(R"(
        QTreeWidget::item:selected, QTreeWidget::branch:selected {
            background: %1;
            color: palette(text);
        }
    )").arg(selection.name()));
    m_instance->setStyleSheet(QStringLiteral(R"(
        QPushButton:enabled {
            background: %1;
            color: white;
            border-color: %1;
            font-weight: 600;
        }
        QPushButton:hover:enabled { background: %2; }
        QPushButton:focus { border-color: palette(text); }
    )").arg(accent.darker(125).name(), accent.darker(150).name()));

    const auto text = theme.text().color();
    m_preview->verticalScrollBar()->setStyleSheet(QStringLiteral(R"(
        QScrollBar:vertical {
            background: palette(base);
            width: 11px;
            border: none;
        }
        QScrollBar::handle:vertical {
            background: rgba(%1, %2, %3, 112);
            min-height: 26px;
            margin: 0 2px;
            border-radius: 3px;
        }
        QScrollBar::handle:vertical:hover, QScrollBar::handle:vertical:pressed {
            background: rgba(%1, %2, %3, 158);
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0;
        }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
            background: transparent;
        }
    )").arg(text.red()).arg(text.green()).arg(text.blue()));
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
    const auto definitions = data->definitions();
    auto* root = m_tree->invisibleRootItem();
    auto addFolder = [&](QTreeWidgetItem* parent, const QStringList& path,
                         const QString& label) {
        auto*& folder = categories[path.join(QLatin1Char('/'))];
        if (!folder)
        {
            folder = new QTreeWidgetItem(parent, {label});
            folder->setIcon(0, folderIcon);
            auto font = m_tree->font();
            font.setWeight(QFont::DemiBold);
            folder->setFont(0, font);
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
        item->setIcon(0, blueprintIcon(definition.iconId));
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
    m_instance->setEnabled(selected);
    m_editable->setEnabled(selected);
    m_edit->setEnabled(selected);
    m_delete->setEnabled(selected);
    m_export->setEnabled(selected);
    m_import->setEnabled(data);
    m_preview->setVisible(selected);
    if (definition) updatePreview(*definition);
    else m_preview->clear();
}

void
Page::updatePreview(const Definition& definition)
{
    auto* document = m_preview->document();
    document->clear();
    QTextCursor cursor(document);
    const auto palette = m_preview->palette();
    const auto size = QFontInfo(m_preview->font()).pointSizeF();

    QTextCharFormat categoryFormat;
    categoryFormat.setForeground(palette.link());
    categoryFormat.setFontWeight(QFont::DemiBold);
    const auto category = categoryPath(definition.category);
    cursor.insertText(category.isEmpty() ? tr("Uncategorized")
                                         : category.join(QStringLiteral(" / ")),
                      categoryFormat);

    QTextBlockFormat titleBlock;
    titleBlock.setTopMargin(8);
    titleBlock.setBottomMargin(8);
    QTextCharFormat titleFormat;
    titleFormat.setFontPointSize(size * 1.5);
    titleFormat.setFontWeight(QFont::Bold);
    cursor.insertBlock(titleBlock, titleFormat);
    if (!definition.iconId.isEmpty())
    {
        constexpr int iconSize = 20;
        const auto pixmap = blueprintIcon(definition.iconId).pixmap(
            QSize(iconSize, iconSize) * m_preview->devicePixelRatioF());
        const auto imageUrl = QStringLiteral("blueprint-icon:/current");
        document->addResource(QTextDocument::ImageResource, QUrl(imageUrl), pixmap);
        QTextImageFormat image;
        image.setName(imageUrl);
        image.setWidth(iconSize);
        image.setHeight(iconSize);
        image.setVerticalAlignment(QTextCharFormat::AlignMiddle);
        cursor.insertImage(image);
        cursor.insertText(QStringLiteral("  "), titleFormat);
    }
    cursor.insertText(definition.name, titleFormat);

    if (!definition.description.isEmpty())
    {
        cursor.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
        QTextDocument markdown;
        markdown.setDefaultFont(document->defaultFont());
        setDescriptionMarkdown(markdown, definition.description);
        cursor.insertFragment(QTextDocumentFragment(&markdown));
    }

    QTextBlockFormat inputsBlock;
    inputsBlock.setTopMargin(12);
    inputsBlock.setBottomMargin(6);
    QTextCharFormat headingFormat;
    headingFormat.setFontPointSize(size * 1.1);
    headingFormat.setFontWeight(QFont::DemiBold);
    cursor.insertBlock(inputsBlock, headingFormat);
    cursor.insertText(tr("Inputs"));

    if (definition.inputs.isEmpty())
    {
        cursor.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
        cursor.insertText(tr("This blueprint has no public inputs."));
    }
    else
    {
        QString error;
        const auto workflow = restore(definition, error);
        QTextTableFormat tableFormat;
        tableFormat.setBorder(0);
        tableFormat.setBorderCollapse(true);
        tableFormat.setCellPadding(0);
        tableFormat.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        tableFormat.setColumnWidthConstraints({
            QTextLength(QTextLength::PercentageLength, 70),
            QTextLength(QTextLength::PercentageLength, 30)
        });
        auto* table = cursor.insertTable(definition.inputs.size(), 2, tableFormat);

        QTextTableCellFormat cellFormat;
        cellFormat.setTopBorder(1);
        cellFormat.setTopBorderStyle(QTextFrameFormat::BorderStyle_Solid);
        cellFormat.setTopBorderBrush(palette.midlight());
        cellFormat.setTopPadding(5);
        cellFormat.setBottomPadding(5);
        QTextCharFormat nameFormat;
        nameFormat.setFontWeight(QFont::DemiBold);
        QTextBlockFormat typeBlock;
        typeBlock.setAlignment(Qt::AlignRight);
        QTextCharFormat typeFormat;
        typeFormat.setFontPointSize(size * 0.9);
        auto typeColor = palette.text().color();
        typeColor.setAlphaF(0.8);
        typeFormat.setForeground(typeColor);

        int row = 0;
        for (const auto& input : definition.inputs)
        {
            auto nameCell = table->cellAt(row, 0);
            auto typeCell = table->cellAt(row, 1);
            nameCell.setFormat(cellFormat);
            typeCell.setFormat(cellFormat);
            auto name = nameCell.firstCursorPosition();
            name.insertText(input.name, nameFormat);
            if (!input.description.isEmpty())
            {
                name.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
                name.insertText(input.description);
            }
            if (workflow)
            {
                auto type = typeCell.firstCursorPosition();
                type.setBlockFormat(typeBlock);
                type.insertText(inputType(resolve(*workflow, input)), typeFormat);
            }
            ++row;
        }
    }
    m_preview->moveCursor(QTextCursor::Start);
    m_preview->verticalScrollBar()->setValue(0);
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
           !qobject_cast<BlueprintTask*>(source);
}

bool
Page::canConfigure(GtTask* task) const
{
    return qobject_cast<BlueprintTask*>(task) && task->isReady() &&
           isCurrent(task->findParent<GtProject*>());
}

void
Page::inspect(GtTask* task)
{
    const auto* instance = qobject_cast<BlueprintTask*>(task);
    if (!instance) return;
    QString error;
    const auto definition = instance->definition(error);
    auto workflow = definition ? restore(*definition, error) : nullptr;
    if (!workflow) return showError(error);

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
    append(append, *workflow, nullptr);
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
    if (!editInterface(definition, *captured, tr("Create Blueprint"), this) || !isCurrent(project) ||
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
    if (!data || &group != currentGroup()) return {};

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
    const auto definition = data->definition(id);
    if (!definition) return;

    QPointer<GtTaskGroup> target(group);
    QPointer<GtProject> project(gtApp->currentProject());
    QPointer<Catalog> guardedData(data);
    QString error;
    QList<Input> inputs;
    std::unique_ptr<GtTask> task;
    if (editable)
    {
        task = instantiate(*definition, inputs, error);
    }
    else
    {
        auto instance = BlueprintTask::create(*definition, error);
        if (!instance) return showError(error);
        if (!configureInputs(*instance, *project,
                             tr("Create Instance from %1").arg(definition->name), {}, this))
        {
            return;
        }
        task = std::move(instance);
    }
    if (!task) return showError(error);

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
        index = gtDataModel->appendChild(std::move(task), target);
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
    auto staged = gt::unique_qobject_cast<BlueprintTask>(std::unique_ptr<GtObject>(task->clone()));
    if (!staged) return showError(tr("Could not prepare the task for configuration."));

    QString error;
    const auto snapshot = staged->definition(error);
    if (!snapshot) return showError(error);
    if (!configureInputs(*staged, *project, tr("Configure Blueprint Inputs"),
                         tr("Blueprint: %1").arg(snapshot->name), this) ||
        !isCurrent(project) || !guardedTask || !canConfigure(guardedTask))
    {
        return;
    }

    const auto configured = staged->toMemento();
    if (configured.toByteArray() == guardedTask->toMemento().toByteArray()) return;
    auto command = gtApp->makeCommand(guardedTask, tr("Configure blueprint inputs"));
    guardedTask->fromMemento(configured);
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
    if (!editInterface(*definition, *task, tr("Edit Blueprint"), this) || !data || data != catalog() ||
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
