/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_BLUEPRINTICONS_H
#define GT_BLUEPRINTICONS_H

#include <QIcon>
#include <QString>

#include <optional>

class QWidget;

namespace gt::blueprints
{

QIcon blueprintIcon(const QString& id);
QString blueprintIconName(const QString& id);
std::optional<QString> chooseBlueprintIcon(const QString& currentId, QWidget* parent);

}

#endif
