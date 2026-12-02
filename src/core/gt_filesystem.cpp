/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 * Author: Martin Siggel <martin.siggel@dlr.de>
 */

#include "gt_filesystem.h"

#include <QDir>

#include <QRegularExpression>

namespace
{

void
dirEntriesImpl(const QDir& dir, const QString& prefix, bool recursive,
               bool skipLinks, QStringList& result)
{
    if (!dir.exists())
    {
        return;
    }

    const auto linkFilter = skipLinks ? QDir::Filters(QDir::NoSymLinks)
                                     : QDir::Filters{};
    auto files = dir.entryList(QDir::Files | linkFilter);
    std::transform(files.begin(), files.end(), files.begin(),
                   [&prefix](const QString& fname) {
        return prefix + fname;
    });

    result.append(std::move(files));

    if (recursive)
    {
        const auto directories = dir.entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot | linkFilter);
        for (const auto& directory : directories)
        {
            if (skipLinks && directory.isJunction()) continue;
            dirEntriesImpl(QDir(directory.filePath()),
                           prefix + directory.fileName() + QLatin1Char('/'),
                           true, skipLinks, result);
        }
    }

    return;
}

QStringList
listEntries(const QDir& dir, bool recursive, const QRegularExpression& expr,
            bool skipLinks)
{
    QStringList files;
    dirEntriesImpl(dir, {}, recursive, skipLinks, files);

    // filter according to expr
    QStringList filesFiltered;
    std::copy_if(files.begin(), files.end(), std::back_inserter(filesFiltered),
        [&expr](const QString& fname) {
            return expr.match(fname).hasMatch();
        });

    return filesFiltered;
}

} // namespace

QStringList
gt::filesystem::directoryEntries(const QDir& dir, bool recursive,
                                 const QRegularExpression& expr)
{
    return listEntries(dir, recursive, expr, false);
}

QStringList
gt::filesystem::directoryEntriesWithoutLinks(const QDir& dir, bool recursive,
                                             const QRegularExpression& expr)
{
    return listEntries(dir, recursive, expr, true);
}

bool
gt::filesystem::isValidRelativeDirectory(const QString& path)
{
    static const QRegularExpression invalidChars(
        QStringLiteral(R"([\\:<>"|?*\x00-\x1f])"));
    static const QRegularExpression deviceName(
        QStringLiteral(R"(\A(CON|PRN|AUX|NUL|COM[1-9\x{00B9}\x{00B2}\x{00B3}]|LPT[1-9\x{00B9}\x{00B2}\x{00B3}])(?:\.|\z))"),
        QRegularExpression::CaseInsensitiveOption);
    if (path.contains(invalidChars)) return false;

    const auto parts = path.split(QLatin1Char('/'));
    return std::all_of(parts.cbegin(), parts.cend(), [](const QString& part) {
        return !part.isEmpty() &&
               part == part.trimmed() && !part.endsWith(QLatin1Char('.')) &&
               !deviceName.match(part).hasMatch();
    });
}

bool
gt::filesystem::isLiteralFileSuffix(const QString& suffix)
{
    static const QRegularExpression literalSuffix(
        QStringLiteral(R"(\A(\.[A-Za-z0-9_-]+)+\z)"));
    return literalSuffix.match(suffix).hasMatch();
}

bool
gt::filesystem::isSafeRelativeDirectory(const QDir& root,
                                        const QString& relativePath)
{
    if (!isValidRelativeDirectory(relativePath)) return false;

    QDir current(root);
    for (const auto& part : relativePath.split(QLatin1Char('/')))
    {
        const QFileInfo dir(current.filePath(part));
        if (dir.isSymLink() || dir.isJunction()) return false;
        if (dir.exists() && !dir.isDir()) return false;
        current.setPath(dir.filePath());
    }
    return true;
}


gt::filesystem::CopyStatus
gt::filesystem::copyDir(const QDir& originDirectory, const QDir& destinationDirectory,
                 int flags, const QRegularExpression& reFilter)
{

    if (!originDirectory.exists())
    {
        return CopyStatus::SrcNotExists;
    }

    if (!destinationDirectory.exists())
    {
        destinationDirectory.mkpath(".");
    }

    auto files = directoryEntries(originDirectory, flags & Recursive, reFilter);

    foreach (QString fileName, files)
    {
        QString targetFileName = destinationDirectory.path() + "/" + fileName;

        QFileInfo targetFileInfo(targetFileName);

        // qfile does not overwrite files
        if (targetFileInfo.exists() && flags & OverwriteFiles)
        {
            QFile(targetFileName).remove();
        }

        if (!targetFileInfo.exists() || flags & OverwriteFiles)
        {
            auto subDir = targetFileInfo.dir();
            if (!subDir.exists()) QDir().mkpath(subDir.absolutePath());

            QFile::copy(originDirectory.path() + "/" + fileName,
                        targetFileName);
        }
    }

    /*! Possible race-condition mitigation? */
    QDir finalDestination(destinationDirectory);
    finalDestination.refresh();

    if (finalDestination.exists())
    {
        return CopyStatus::Success;
    }

    return CopyStatus::Error;
}
