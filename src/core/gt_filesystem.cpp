/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 * Author: Martin Siggel <martin.siggel@dlr.de>
 */

#include "gt_filesystem.h"
#include "internal/gt_filesystem_p.h"

#include <QDir>
#include <QRegularExpression>

namespace
{

constexpr auto allEntries =
    QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;

enum class Entries
{
    Files,
    FilesWithoutFollowingLinks,
    CompleteTree
};

bool
isLink(const QFileInfo& entry)
{
    return entry.isSymLink() || entry.isJunction();
}

bool
collectEntries(const QDir& dir, const QString& prefix, bool recursive,
               const QRegularExpression& filter, Entries mode,
               QStringList& paths)
{
    const bool wholeTree = mode == Entries::CompleteTree;
    if (wholeTree &&
        (!dir.isReadable() || isLink(QFileInfo(dir.absolutePath()))))
        return false;

    auto filters = QDir::Filters(QDir::Files | QDir::NoDotAndDotDot);
    if (recursive) filters |= QDir::Dirs;
    if (mode != Entries::Files) filters |= QDir::Hidden | QDir::System;
    if (wholeTree) filters = allEntries;

    auto sorting = dir.sorting();
    sorting.setFlag(QDir::DirsFirst, false);
    sorting |= QDir::DirsLast;

    const auto entries = dir.entryInfoList(filters, sorting);
    for (const auto& entry : entries)
    {
        const auto relative = prefix + entry.fileName();
        const bool linked = mode != Entries::Files && isLink(entry);
        const auto childPrefix = relative + QLatin1Char('/');
        if (wholeTree &&
            !filter.match(entry.isDir() ? childPrefix : relative).hasMatch())
            continue;

        if (entry.isDir() && !linked)
        {
            if (!recursive) continue;
            if (wholeTree) paths.append(relative);
            if (!collectEntries(QDir(entry.filePath()), childPrefix, recursive,
                                filter, mode, paths))
                return false;
        }
        else if (filter.match(relative).hasMatch() || wholeTree)
        {
            if (wholeTree && (linked || !entry.isFile())) return false;
            // Restore sees links as leaves so it can reject them explicitly.
            if (linked || entry.isFile() || mode == Entries::Files)
                paths.append(relative);
        }
    }
    return true;
}

QStringList
listEntries(const QDir& dir, bool recursive, const QRegularExpression& filter,
            Entries mode)
{
    QStringList files;
    collectEntries(dir, {}, recursive, filter, mode, files);
    return files;
}

} // namespace

QStringList
gt::filesystem::directoryEntries(const QDir& dir, bool recursive,
                                 const QRegularExpression& expr)
{
    return listEntries(dir, recursive, expr, Entries::Files);
}

QStringList
gt::filesystem::detail::directoryEntriesWithoutFollowingLinks(
    const QDir& dir, bool recursive, const QRegularExpression& expr)
{
    return listEntries(dir, recursive, expr,
                       Entries::FilesWithoutFollowingLinks);
}

bool
gt::filesystem::detail::isSafeRelativeDirectory(const QDir& root,
                                                const QString& path)
{
    const QFileInfo rootInfo(root.absolutePath());
    if (isLink(rootInfo) || (rootInfo.exists() && !rootInfo.isDir()))
        return false;

#ifdef Q_OS_WIN
    if (path.contains(QLatin1Char(':'))) return false;
#endif

    QDir current(root);
    for (const auto& part :
         QDir::fromNativeSeparators(path).split(QLatin1Char('/')))
    {
        if (part.isEmpty() || part == QLatin1String(".") ||
            part == QLatin1String("..") || part.contains(QChar::Null))
            return false;
        const QFileInfo entry(current.absolutePath() + QLatin1Char('/') + part);
        if (isLink(entry) || (entry.exists() && !entry.isDir())) return false;
        current.setPath(entry.filePath());
    }
    return true;
}

gt::filesystem::CopyStatus
gt::filesystem::copyDir(const QDir& originDirectory,
                        const QDir& destinationDirectory, int flags,
                        const QRegularExpression& reFilter)
{
    if (!originDirectory.exists()) return CopyStatus::SrcNotExists;

    const bool complete = flags & detail::CompleteTree;
    if (complete &&
        (isLink(QFileInfo(originDirectory.absolutePath())) ||
         isLink(QFileInfo(destinationDirectory.absolutePath())) ||
         originDirectory.absolutePath() == destinationDirectory.absolutePath()))
        return CopyStatus::Error;

    if (!destinationDirectory.mkpath(QStringLiteral(".")))
        return CopyStatus::CannotWriteTarget;

    QStringList paths;
    const auto mode = complete ? Entries::CompleteTree : Entries::Files;
    if (!collectEntries(originDirectory, {}, flags & Recursive, reFilter, mode,
                        paths))
        return CopyStatus::Error;

    // Snapshot the source paths before copying. A backup may live below it.
    for (const auto& relative : paths)
    {
        const QFileInfo source(originDirectory.absolutePath() +
                               QLatin1Char('/') + relative);
        const QFileInfo target(destinationDirectory.absolutePath() +
                               QLatin1Char('/') + relative);
        if (complete && (isLink(source) || isLink(target)))
            return CopyStatus::Error;
        if (source.isDir())
        {
            if (source.absoluteFilePath() ==
                    destinationDirectory.absolutePath() ||
                !QDir().mkpath(target.absoluteFilePath()))
                return CopyStatus::Error;
            continue;
        }
        if (target.exists())
        {
            if (!(flags & OverwriteFiles))
            {
                if (complete) return CopyStatus::Error;
                continue;
            }
            if (!QFile::remove(target.filePath())) return CopyStatus::Error;
        }
        if (!QDir().mkpath(target.absolutePath()) ||
            !QFile::copy(source.filePath(), target.filePath()))
            return CopyStatus::Error;
    }
    return CopyStatus::Success;
}
