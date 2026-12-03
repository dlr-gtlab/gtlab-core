/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_FILESYSTEM_P_H
#define GT_FILESYSTEM_P_H

#include <QDir>
#include <QRegularExpression>

namespace gt
{
namespace filesystem
{

QStringList directoryEntriesWithoutLinks(const QDir& dir, bool recursive,
                                         const QRegularExpression& filter = {});
bool isValidRelativeDirectory(const QString& path);
bool isSafeRelativeDirectory(const QDir& root, const QString& relativePath);

} // namespace filesystem
} // namespace gt

#endif // GT_FILESYSTEM_P_H
