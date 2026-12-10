/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_FILESYSTEM_P_H
#define GT_FILESYSTEM_P_H

#include <QDir>
#include <QRegularExpression>

namespace gt::filesystem::detail
{

// Internal copyDir mode for backup and project state directories. Includes
// hidden entries and empty directories. A filter may prune a subtree by
// rejecting its relative directory path with a trailing slash.
inline constexpr int CompleteTree = 4;

QStringList directoryEntriesWithoutFollowingLinks(
    const QDir& dir, bool recursive, const QRegularExpression& filter = {});
bool isSafeRelativeDirectory(const QDir& root, const QString& path);

} // namespace gt::filesystem::detail

#endif // GT_FILESYSTEM_P_H
