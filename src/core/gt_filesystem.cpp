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
#include <QSet>

#include <algorithm>

namespace
{

constexpr auto allEntries =
    QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;

enum class Entries
{
    Files,
    FilesWithoutFollowingLinks,
    CompleteTree,
    PortableTree
};

bool
isLink(const QFileInfo& entry)
{
    return entry.isSymLink() || entry.isJunction();
}

template <typename Visit>
bool
walkDirectory(const QDir& dir, const QString& prefix, bool recursive,
              const QRegularExpression& filter, Entries mode,
              const Visit& visit)
{
    const bool wholeTree =
        mode == Entries::CompleteTree || mode == Entries::PortableTree;
    if (wholeTree &&
        (!dir.isReadable() || isLink(QFileInfo(dir.absolutePath()))))
        return false;

    auto filters = QDir::Filters(QDir::Files | QDir::NoDotAndDotDot);
    if (recursive) filters |= QDir::Dirs;
    if (wholeTree) filters = allEntries;
    if (mode == Entries::FilesWithoutFollowingLinks)
        filters |= QDir::Hidden | QDir::System;
    auto sorting = dir.sorting();
    sorting.setFlag(QDir::DirsFirst, false);
    sorting |= QDir::DirsLast;

    QSet<QString> seen;
    const auto entries = dir.entryInfoList(filters, sorting);
    for (const auto& entry : entries)
    {
        const auto relative = prefix + entry.fileName();
        if (mode == Entries::FilesWithoutFollowingLinks && isLink(entry))
        {
            // Report the link as a leaf so restore can reject it explicitly.
            if (filter.match(relative).hasMatch() && !visit(entry, relative))
                return false;
            continue;
        }
        if (mode == Entries::FilesWithoutFollowingLinks && !entry.isDir() &&
            !entry.isFile())
            continue;
        const bool directory = entry.isDir();
        const auto childPrefix = relative + QLatin1Char('/');
        if (wholeTree)
        {
            // In a complete copy the filter may exclude whole subtrees.
            if (!filter.match(directory ? childPrefix : relative).hasMatch())
                continue;
            if (isLink(entry) || (!directory && !entry.isFile())) return false;
        }
        if (mode == Entries::PortableTree)
        {
            const auto key = entry.fileName().toCaseFolded();
            if (!gt::filesystem::isValidRelativeDirectory(entry.fileName()) ||
                seen.contains(key) || !entry.isReadable())
                return false;
            seen.insert(key);
        }

        if (directory)
        {
            if (!recursive) continue;
            if (wholeTree && !visit(entry, relative)) return false;
            if (!walkDirectory(QDir(entry.filePath()), childPrefix, recursive,
                               filter, mode, visit))
                return false;
        }
        else if ((wholeTree || filter.match(relative).hasMatch()) &&
                 !visit(entry, relative))
        {
            return false;
        }
    }
    return true;
}

QStringList
listEntries(const QDir& dir, bool recursive, const QRegularExpression& filter,
            Entries mode)
{
    QStringList files;
    walkDirectory(dir, {}, recursive, filter, mode,
                  [&files](const QFileInfo&, const QString& relative) {
                      files.append(relative);
                      return true;
                  });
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
gt::filesystem::directoryEntriesWithoutFollowingLinks(
    const QDir& dir, bool recursive, const QRegularExpression& expr)
{
    return listEntries(dir, recursive, expr,
                       Entries::FilesWithoutFollowingLinks);
}

bool
gt::filesystem::isValidRelativeDirectory(const QString& path)
{
    static const QRegularExpression invalidChars(
        QStringLiteral(R"([\\:<>"|?*\x00-\x1f])"));
    static const QRegularExpression deviceName(
        QStringLiteral(
            R"(\A(CON|PRN|AUX|NUL|COM[1-9\x{00B9}\x{00B2}\x{00B3}]|LPT[1-9\x{00B9}\x{00B2}\x{00B3}])(?:\.|\z))"),
        QRegularExpression::CaseInsensitiveOption);
    if (path.contains(invalidChars)) return false;

    const auto parts = path.split(QLatin1Char('/'));
    return std::all_of(parts.cbegin(), parts.cend(), [](const QString& part) {
        return !part.isEmpty() && part == part.trimmed() &&
               !part.endsWith(QLatin1Char('.')) &&
               !deviceName.match(part).hasMatch();
    });
}

bool
gt::filesystem::isSafeRelativeDirectory(const QDir& root,
                                        const QString& relativePath,
                                        bool portable)
{
    const QFileInfo rootInfo(root.absolutePath());
    if (isLink(rootInfo) || (rootInfo.exists() && !rootInfo.isDir()) ||
        (portable && !isValidRelativeDirectory(relativePath)))
        return false;

#ifdef Q_OS_WIN
    if (relativePath.contains(QLatin1Char('\\')) ||
        relativePath.contains(QLatin1Char(':')))
        return false;
#endif

    QDir current(root);
    for (const auto& part : relativePath.split(QLatin1Char('/')))
    {
        if (part.isEmpty() || part == QLatin1String(".") ||
            part == QLatin1String("..") || part.contains(QChar::Null))
            return false;

        const QFileInfo dir(current.absolutePath() + QLatin1Char('/') + part);
        if (isLink(dir) || (dir.exists() && !dir.isDir())) return false;
        if (portable)
        {
            const auto names = current.entryList(allEntries);
            if (std::any_of(
                    names.cbegin(), names.cend(), [&part](const auto& name) {
                        return name != part &&
                               name.compare(part, Qt::CaseInsensitive) == 0;
                    }))
                return false;
        }

        current.setPath(dir.filePath());
    }
    return true;
}

bool
gt::filesystem::isSafeDirectoryTree(const QDir& dir)
{
    const QFileInfo root(dir.absolutePath());
    if (isLink(root) || (root.exists() && !root.isDir())) return false;
    return !root.exists() ||
           walkDirectory(dir, {}, true, {}, Entries::PortableTree,
                         [](const QFileInfo&, const QString&) { return true; });
}

gt::filesystem::CopyStatus
gt::filesystem::copyDir(const QDir& originDirectory,
                        const QDir& destinationDirectory, int flags,
                        const QRegularExpression& reFilter)
{
    if (!originDirectory.exists()) return CopyStatus::SrcNotExists;

    const bool portable = flags & CompletePortableTree;
    const bool complete = portable || (flags & CompleteTree);
    if (complete &&
        (isLink(QFileInfo(originDirectory.absolutePath())) ||
         isLink(QFileInfo(destinationDirectory.absolutePath())) ||
         originDirectory.absolutePath() == destinationDirectory.absolutePath()))
        return CopyStatus::Error;

    if (!destinationDirectory.mkpath(QStringLiteral(".")))
        return CopyStatus::CannotWriteTarget;

    const auto copyEntry = [&](const QFileInfo& source,
                               const QString& relative) {
        const QFileInfo target(destinationDirectory.absolutePath() +
                               QLatin1Char('/') + relative);
        if (complete && isLink(target)) return false;
        if (source.isDir())
        {
            // A backup may live below the source. Its subtree must be excluded.
            if (source.absoluteFilePath() ==
                destinationDirectory.absolutePath())
                return false;
            return QDir().mkpath(target.absoluteFilePath());
        }
        if (target.exists())
        {
            if (!(flags & OverwriteFiles)) return !complete;
            if (!QFile::remove(target.filePath())) return false;
        }
        return QDir().mkpath(target.absolutePath()) &&
               QFile::copy(source.filePath(), target.filePath());
    };
    if (complete)
    {
        return walkDirectory(originDirectory, {}, flags & Recursive, reFilter,
                             portable ? Entries::PortableTree
                                      : Entries::CompleteTree,
                             copyEntry)
                   ? CopyStatus::Success
                   : CopyStatus::Error;
    }

    // Keep the original file selection when copying into a nested directory.
    const auto files =
        directoryEntries(originDirectory, flags & Recursive, reFilter);
    for (const auto& file : files)
    {
        const QFileInfo source(originDirectory.absolutePath() +
                               QLatin1Char('/') + file);
        // Keep the side-effecting copy and its error handling together.
        // cppcheck-suppress useStlAlgorithm
        if (!copyEntry(source, file)) return CopyStatus::Error;
    }
    return CopyStatus::Success;
}
