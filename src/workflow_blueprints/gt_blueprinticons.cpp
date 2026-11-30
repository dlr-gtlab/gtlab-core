/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprinticons.h"

#include "gt_icons.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPushButton>
#include <QRegularExpression>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QVBoxLayout>

namespace gt::blueprints
{
namespace
{
const QStringList&
builtInIconIds()
{
    static const auto ids = [] {
        const QStringList pattern{QStringLiteral("*.svg")};
        auto result = QDir(QStringLiteral(":/icons")).entryList(pattern, QDir::Files);
        const auto letters = QDir(QStringLiteral(":/icons/letters"))
                                 .entryList(pattern, QDir::Files);
        for (const auto& file : letters) result.append(QStringLiteral("letters/") + file);
        return result;
    }();
    return ids;
}

QString
displayName(const QString& id)
{
    constexpr auto extensionLength = 4;
    auto label = id.chopped(extensionLength);
    if (label.startsWith(QLatin1String("letters/")))
    {
        auto letter = label.at(label.indexOf(QLatin1Char('/')) + 1);
        if (label.endsWith(QLatin1String("_capital"))) letter = letter.toUpper();
        return QObject::tr("Letter %1").arg(letter);
    }

    const auto suffix = QLatin1String("_custom");
    if (label.endsWith(suffix)) label.chop(suffix.size());
    static const QRegularExpression wordBoundary(QStringLiteral("([a-z0-9])([A-Z])"));
    label.replace(wordBoundary, QStringLiteral("\\1 \\2"));
    label.replace(QLatin1Char('_'), QLatin1Char(' '));
    label[0] = label.at(0).toUpper();
    return label;
}
}

QIcon
blueprintIcon(const QString& id)
{
    static QHash<QString, QIcon> icons;
    const auto cached = icons.constFind(id);
    if (cached != icons.cend()) return cached.value();

    if (builtInIconIds().contains(id))
    {
        const QIcon icon = gt::gui::getIcon(id);
        icons.insert(id, icon);
        return icon;
    }
    return gt::gui::icon::fileDoc();
}

QString
blueprintIconName(const QString& id)
{
    return builtInIconIds().contains(id) ? displayName(id) : QObject::tr("Default icon");
}

std::optional<QString>
chooseBlueprintIcon(const QString& currentId, QWidget* parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Choose Blueprint Icon"));
    dialog.resize(640, 450);
    QVBoxLayout layout(&dialog);
    layout.setContentsMargins(14, 12, 14, 12);
    layout.setSpacing(8);

    auto* search = new QLineEdit(&dialog);
    search->setAccessibleName(QObject::tr("Search icons"));
    search->setPlaceholderText(QObject::tr("Search icons…"));
    search->setClearButtonEnabled(true);
    search->addAction(gt::gui::icon::search(), QLineEdit::LeadingPosition);
    search->setStyleSheet(QStringLiteral(R"(
        QLineEdit {
            padding: 5px 6px;
            border: 1px solid palette(mid);
            border-radius: 4px;
            background: palette(base);
        }
        QLineEdit:focus { border-color: palette(highlight); }
    )"));
    layout.addWidget(search);

    auto* model = new QStandardItemModel(&dialog);
    QModelIndex current;
    for (const auto& id : builtInIconIds())
    {
        auto* item = new QStandardItem(blueprintIcon(id), displayName(id));
        item->setData(id);
        item->setToolTip(item->text());
        item->setSizeHint(QSize(96, 66));
        model->appendRow(item);
        if (id == currentId) current = item->index();
    }
    auto* matches = new QSortFilterProxyModel(&dialog);
    matches->setSourceModel(model);
    matches->setFilterCaseSensitivity(Qt::CaseInsensitive);
    matches->setSortCaseSensitivity(Qt::CaseInsensitive);
    matches->sort(0);

    auto* view = new QListView(&dialog);
    view->setAccessibleName(QObject::tr("Blueprint icons"));
    view->setModel(matches);
    view->setViewMode(QListView::IconMode);
    view->setResizeMode(QListView::Adjust);
    view->setMovement(QListView::Static);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setUniformItemSizes(true);
    view->setWordWrap(true);
    view->setIconSize(QSize(30, 30));
    view->setGridSize(QSize(100, 72));
    layout.addWidget(view, 1);
    view->setCurrentIndex(matches->mapFromSource(current));
    if (view->currentIndex().isValid()) view->scrollTo(view->currentIndex());

    auto* empty = new QLabel(QObject::tr("No matching icons."), &dialog);
    empty->setAlignment(Qt::AlignCenter);
    empty->setVisible(matches->rowCount() == 0);
    layout.addWidget(empty, 1);
    view->setVisible(matches->rowCount() != 0);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    auto* reset = buttons->addButton(QObject::tr("Use Default"), QDialogButtonBox::ResetRole);
    auto* choose = buttons->addButton(QObject::tr("Choose Icon"), QDialogButtonBox::AcceptRole);
    choose->setDefault(true);
    choose->setEnabled(view->currentIndex().isValid());
    layout.addWidget(buttons);

    QObject::connect(search, &QLineEdit::textChanged, &dialog, [=](const QString& text) {
        matches->setFilterFixedString(text.trimmed());
        const bool hasMatches = matches->rowCount() > 0;
        empty->setVisible(!hasMatches);
        view->setVisible(hasMatches);
        if (hasMatches && !view->currentIndex().isValid())
        {
            view->setCurrentIndex(matches->index(0, 0));
        }
    });
    QObject::connect(view->selectionModel(), &QItemSelectionModel::currentChanged,
                     choose, [choose](const QModelIndex& index) {
        choose->setEnabled(index.isValid());
    });

    std::optional<QString> result;
    auto accept = [&](const QModelIndex& index) {
        if (!index.isValid()) return;
        result = index.data(Qt::UserRole + 1).toString();
        dialog.accept();
    };
    QObject::connect(view, &QListView::doubleClicked, &dialog, accept);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        accept(view->currentIndex());
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(reset, &QPushButton::clicked, &dialog, [&] {
        result.emplace();
        dialog.accept();
    });
    search->setFocus();
    dialog.exec();
    return result;
}

}
