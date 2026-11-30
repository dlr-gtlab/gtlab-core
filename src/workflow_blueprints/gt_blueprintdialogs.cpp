/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprintdialogs.h"
#include "gt_blueprintdescription.h"
#include "gt_blueprinticons.h"
#include "gt_blueprinttask.h"

#include "gt_colors.h"
#include "gt_processcomponent.h"
#include "gt_project.h"
#include "gt_propertytreeview.h"
#include "gt_task.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFrame>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace gt::blueprints;

namespace
{
class PropertyColumnDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QWidget* createEditor(QWidget*, const QStyleOptionViewItem&,
                          const QModelIndex&) const override
    {
        return nullptr;
    }
};

QDialogButtonBox*
dialogButtons(QDialog& dialog, QVBoxLayout& layout)
{
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                     &dialog);
    QObject::connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout.addWidget(box);
    return box;
}

QWidget*
descriptionPage(QPlainTextEdit* source, QWidget* parent)
{
    auto* page = new QWidget(parent);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 10, 0, 0);
    layout->setSpacing(6);

    auto* modes = new QTabBar(page);
    modes->setObjectName(QStringLiteral("descriptionModes"));
    modes->setAccessibleName(QObject::tr("Description mode"));
    modes->setExpanding(false);
    modes->addTab(QObject::tr("Write"));
    modes->addTab(QObject::tr("Preview"));
    auto* hint = new QLabel(QObject::tr("Markdown supported"), page);
    hint->setObjectName(QStringLiteral("editorHint"));
    auto* toolbar = new QHBoxLayout;
    toolbar->addWidget(modes);
    toolbar->addStretch();
    toolbar->addWidget(hint);
    layout->addLayout(toolbar);

    auto* content = new QStackedWidget(page);
    content->setObjectName(QStringLiteral("descriptionContent"));
    auto* preview = new DescriptionBrowser(content);
    preview->setObjectName(QStringLiteral("descriptionPreview"));
    preview->setAccessibleName(QObject::tr("Description preview"));
    preview->setPlaceholderText(QObject::tr("No description yet."));
    auto previewFont = preview->font();
    previewFont.setPointSizeF(QFontInfo(previewFont).pointSizeF() + 1);
    preview->setFont(previewFont);
    preview->document()->setDocumentMargin(12);

    auto sourceFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    sourceFont.setPointSizeF(QFontInfo(previewFont).pointSizeF());
    source->setFont(sourceFont);
    source->setObjectName(QStringLiteral("descriptionSource"));
    source->setAccessibleName(QObject::tr("Blueprint description in Markdown"));
    source->setPlaceholderText(QObject::tr("Describe what the blueprint does and how to use it."));
    source->setTabChangesFocus(true);
    source->setFrameShape(QFrame::NoFrame);
    source->document()->setDocumentMargin(12);
    content->addWidget(source);
    content->addWidget(preview);
    layout->addWidget(content, 1);
    QObject::connect(modes, &QTabBar::currentChanged, page, [=](int index) {
        if (content->widget(index) == preview)
        {
            setDescriptionMarkdown(*preview->document(), source->toPlainText());
        }
        content->setCurrentIndex(index);
    });

    return page;
}

}

bool
gt::blueprints::editInterface(Definition& definition, GtTask& task,
                              const QString& title, QWidget* parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.resize(850, 530);
    dialog.setStyleSheet(QStringLiteral(R"(
        QLabel#editorFieldLabel { font-weight: 600; }
        QLineEdit#editorName, QLineEdit#editorCategory, QPushButton#editorIcon {
            padding: 6px 8px;
            border: 1px solid palette(mid);
            border-radius: 4px;
            background: palette(base);
        }
        QLineEdit#editorName:focus, QLineEdit#editorCategory:focus,
        QPushButton#editorIcon:focus {
            border-color: palette(highlight);
        }
        QPushButton#editorIcon:hover { background: palette(alternate-base); }
        QTabBar#editorSections::tab {
            padding: 8px 14px;
            border-bottom: 2px solid transparent;
        }
        QTabBar#editorSections::tab:selected {
            font-weight: 600;
            border-bottom-color: palette(highlight);
        }
        QTabBar#editorSections::tab:focus { background: palette(base); }
        QTabBar#descriptionModes::tab {
            padding: 5px 13px;
            border: 1px solid palette(midlight);
            background: palette(window);
        }
        QTabBar#descriptionModes::tab:selected {
            border-bottom: 2px solid palette(highlight);
            background: palette(base);
        }
        QTabBar#descriptionModes::tab:focus { border-top-color: palette(highlight); }
        QStackedWidget#descriptionContent, QTreeWidget#blueprintInputTable {
            border: 1px solid palette(midlight);
        }
        QPlainTextEdit#descriptionSource { background: palette(alternate-base); }
        QTextBrowser#descriptionPreview { background: palette(base); }
        QTreeWidget#blueprintInputTable::item { min-height: 24px; }
        QFrame#editorFooter { border-top: 1px solid palette(midlight); }
    )"));

    QVBoxLayout layout(&dialog);
    layout.setContentsMargins(18, 16, 18, 12);
    layout.setSpacing(12);

    auto* name = new QLineEdit(definition.name, &dialog);
    name->setObjectName(QStringLiteral("editorName"));
    auto* category = new QLineEdit(definition.category, &dialog);
    category->setObjectName(QStringLiteral("editorCategory"));
    category->setPlaceholderText(QObject::tr("e.g. Aerodynamics / Compressors"));
    auto* iconPicker = new QPushButton(QObject::tr("Choose…"), &dialog);
    iconPicker->setObjectName(QStringLiteral("editorIcon"));
    iconPicker->setAccessibleName(QObject::tr("Choose blueprint icon"));
    iconPicker->setIconSize(QSize(18, 18));
    iconPicker->setAutoDefault(false);
    auto iconId = definition.iconId;
    auto showIcon = [&] {
        const auto icon = blueprintIcon(iconId);
        iconPicker->setIcon(icon);
        iconPicker->setToolTip(blueprintIconName(iconId));
        iconPicker->setAccessibleDescription(iconPicker->toolTip());
        dialog.setWindowIcon(icon);
    };
    showIcon();
    QObject::connect(iconPicker, &QPushButton::clicked, &dialog, [&] {
        if (const auto chosen = chooseBlueprintIcon(iconId, &dialog))
        {
            iconId = *chosen;
            showIcon();
        }
    });
    auto* metadata = new QHBoxLayout;
    metadata->setSpacing(12);
    auto addField = [&](const QString& text, QWidget* field, int stretch) {
        auto* column = new QVBoxLayout;
        column->setSpacing(4);
        auto* label = new QLabel(text, &dialog);
        label->setObjectName(QStringLiteral("editorFieldLabel"));
        label->setBuddy(field);
        column->addWidget(label);
        column->addWidget(field);
        metadata->addLayout(column, stretch);
    };
    addField(QObject::tr("Blueprint name"), name, 3);
    addField(QObject::tr("Category"), category, 2);
    addField(QObject::tr("Icon"), iconPicker, 0);
    layout.addLayout(metadata);

    auto* tabs = new QTabWidget(&dialog);
    tabs->setDocumentMode(true);
    tabs->tabBar()->setObjectName(QStringLiteral("editorSections"));
    layout.addWidget(tabs, 1);
    auto* description = new QPlainTextEdit(definition.description, &dialog);
    tabs->addTab(descriptionPage(description, tabs), QObject::tr("Description"));

    auto* inputPage = new QWidget(tabs);
    auto* inputLayout = new QVBoxLayout(inputPage);
    inputLayout->setContentsMargins(0, 10, 0, 0);
    inputLayout->setSpacing(6);
    auto* inputHint = new QLabel(QObject::tr(
        "Check the properties that users can set on a Blueprint Task."), inputPage);
    inputHint->setWordWrap(true);
    inputLayout->addWidget(inputHint);
    auto* tree = new QTreeWidget(inputPage);
    tree->setObjectName(QStringLiteral("blueprintInputTable"));
    tree->setAccessibleName(QObject::tr("Public inputs"));
    tree->setHeaderLabels({QObject::tr("Task / property"), QObject::tr("Public name"),
                           QObject::tr("Description"), QObject::tr("Group")});
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    tree->setColumnWidth(0, 235);
    tree->setColumnWidth(1, 150);
    tree->setColumnWidth(3, 125);
    tree->setAlternatingRowColors(true);
    tree->setItemDelegateForColumn(0, new PropertyColumnDelegate(tree));
    inputLayout->addWidget(tree, 1);
    const auto inputsTab = tabs->addTab(inputPage, QObject::tr("Inputs"));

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
        auto font = tree->font();
        font.setWeight(QFont::DemiBold);
        item->setFont(0, font);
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

    auto* footer = new QFrame(&dialog);
    footer->setObjectName(QStringLiteral("editorFooter"));
    auto* footerLayout = new QVBoxLayout(footer);
    footerLayout->setContentsMargins(0, 10, 0, 0);
    auto* error = new QLabel(footer);
    error->setWordWrap(true);
    error->setTextFormat(Qt::PlainText);
    error->setStyleSheet(QStringLiteral("color: %1").arg(gt::gui::color::errorText().name()));
    error->hide();
    footerLayout->addWidget(error);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save |
                                         QDialogButtonBox::Cancel, footer);
    buttons->button(QDialogButtonBox::Save)->setStyleSheet(QStringLiteral(R"(
        QPushButton {
            padding: 5px 18px;
            color: white;
            background: %1;
            border: 1px solid %1;
            border-radius: 4px;
            font-weight: 600;
        }
        QPushButton:hover { background: %2; }
        QPushButton:focus { border-color: palette(text); }
    )").arg(gt::gui::color::highlight().darker(125).name(),
             gt::gui::color::highlight().darker(150).name()));
    footerLayout->addWidget(buttons);
    layout.addWidget(footer);

    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const auto newName = name->text().trimmed();
        if (newName.isEmpty())
        {
            error->setText(QObject::tr("Enter a name for the blueprint."));
            error->show();
            name->setFocus();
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
                error->setText(QObject::tr("Enter a public name for each checked property."));
                error->show();
                tabs->setCurrentIndex(inputsTab);
                tree->setCurrentItem(row, 1);
                tree->editItem(row, 1);
                return;
            }
            inputs.append(std::move(input));
        }
        definition.name = newName;
        definition.category = category->text().trimmed();
        definition.iconId = iconId;
        const auto markdown = description->toPlainText();
        definition.description = markdown.trimmed().isEmpty() ? QString{} : markdown;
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
