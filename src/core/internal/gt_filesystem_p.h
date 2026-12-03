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

// Internal copyDir mode for backup and project state directories. Includes
// hidden entries and empty directories. A filter may prune a subtree by
// rejecting its relative directory path with a trailing slash.
inline constexpr int CompleteTree = 4;
// Also reject names and case collisions that cannot be used portably.
inline constexpr int CompletePortableTree = 8;

QStringList directoryEntriesWithoutFollowingLinks(
    const QDir& dir, bool recursive, const QRegularExpression& filter = {});
bool isValidRelativeDirectory(const QString& path);
bool isSafeRelativeDirectory(const QDir& root, const QString& relativePath,
                             bool portable = true);
bool isSafeDirectoryTree(const QDir& dir);

} // namespace filesystem
} // namespace gt

#endif // GT_FILESYSTEM_P_H
