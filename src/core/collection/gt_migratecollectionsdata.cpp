/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_migratecollectionsdata.h"

#include "gt_logging.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>


namespace gt
{
namespace detail
{
namespace collectionmigration
{
namespace
{

QString
canonicalMigrationSource(const QString& sourcePath)
{
    const QFileInfo sourceInfo(sourcePath);
    if (sourceInfo.isSymLink() || sourceInfo.isJunction() ||
        !sourceInfo.isDir())
        return {};

    const QString source = sourceInfo.canonicalFilePath();
    const QString parent = sourceInfo.absoluteDir().canonicalPath();
    if (source.isEmpty() || parent.isEmpty()) return {};

    // Resolve installation path aliases without allowing the source itself
    // to redirect to a different directory.
    const QString expected = QDir(parent).filePath(sourceInfo.fileName());
#ifdef Q_OS_WIN
    if (source.compare(expected, Qt::CaseInsensitive) != 0) return {};
#else
    if (source != expected) return {};
#endif
    return source;
}

bool
isMigrationDestinationSafe(const QString& sourcePath,
                           const QString& destinationPath)
{
    if (destinationPath.isEmpty()) return false;

    const QString source = canonicalMigrationSource(sourcePath);
    if (source.isEmpty()) return false;

    // The destination may be missing. Resolve its nearest existing ancestor
    // so a symbolic link in the path cannot hide an overlap.
    QFileInfo ancestor(QDir(destinationPath).absolutePath());
    while (!ancestor.exists() && !ancestor.isSymLink())
    {
        const QString parent = ancestor.absolutePath();
        if (parent == ancestor.absoluteFilePath()) return false;
        ancestor.setFile(parent);
    }

    const QString resolvedAncestor = ancestor.canonicalFilePath();
    if (resolvedAncestor.isEmpty()) return false;

    const QString relative = QDir(source).relativeFilePath(resolvedAncestor);
    return relative == QStringLiteral("..") ||
           relative.startsWith(QStringLiteral("../")) ||
           QDir::isAbsolutePath(relative);
}

constexpr auto collectionEntries =
    QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;

bool
copyDirectory(const QDir& sourceDir, const QDir& destinationDir)
{
    if (!sourceDir.isReadable())
    {
        gtError() << QObject::tr("Cannot read directory %1 to copy it to %2.")
                         .arg(
                             QDir::toNativeSeparators(sourceDir.absolutePath()),
                             QDir::toNativeSeparators(
                                 destinationDir.absolutePath()));
        return false;
    }

    bool copiedAll = true;
    const auto entries = sourceDir.entryInfoList(collectionEntries, QDir::Name);
    for (const QFileInfo& entry : entries)
    {
        const QString source = entry.absoluteFilePath();
        const QString destination = destinationDir.filePath(entry.fileName());
        if (entry.isSymLink() || entry.isJunction())
        {
            gtError() << QObject::tr(
                             "Could not copy %1 to %2. "
                             "Symbolic links and junctions are unsupported.")
                             .arg(QDir::toNativeSeparators(source),
                                  QDir::toNativeSeparators(destination));
            copiedAll = false;
        }
        else if (entry.isDir())
        {
            if (!destinationDir.mkdir(entry.fileName()))
            {
                gtError() << QObject::tr(
                                 "Could not create directory %1 to copy %2.")
                                 .arg(QDir::toNativeSeparators(destination),
                                      QDir::toNativeSeparators(source));
                copiedAll = false;
            }
            else if (!copyDirectory(QDir(source), QDir(destination)))
            {
                copiedAll = false;
            }
        }
        else if (entry.isFile())
        {
            QFile file(source);
            if (!file.copy(destination))
            {
                gtError() << QObject::tr("Could not copy %1 to %2: %3")
                                 .arg(QDir::toNativeSeparators(source),
                                      QDir::toNativeSeparators(destination),
                                      file.errorString());
                copiedAll = false;
            }
        }
        else
        {
            gtError() << QObject::tr("Could not copy %1 to %2. "
                                     "Unsupported file type.")
                             .arg(QDir::toNativeSeparators(source),
                                  QDir::toNativeSeparators(destination));
            copiedAll = false;
        }
    }

    return copiedAll;
}

} // namespace


bool
migrateCollections(const QString& sourcePath, const QString& destinationPath)
{
    if (!isMigrationDestinationSafe(sourcePath, destinationPath))
    {
        gtError()
            << QObject::tr(
                   "Cannot migrate collections from %1 to %2. "
                   "The source must be a directory at its original location. "
                   "The destination must be outside the source folder.")
                   .arg(QDir::toNativeSeparators(sourcePath),
                        QDir::toNativeSeparators(destinationPath));
        return false;
    }

    if (!QDir().mkpath(destinationPath))
    {
        gtError() << QObject::tr("Could not create directory %1 to copy %2.")
                         .arg(QDir::toNativeSeparators(destinationPath),
                              QDir::toNativeSeparators(sourcePath));
        return false;
    }

    const QDir destination(destinationPath);
    if (!destination.isReadable() || !destination.isEmpty(collectionEntries))
    {
        gtError() << QObject::tr("Cannot migrate collections to %1. "
                                 "The destination must be readable and empty.")
                         .arg(QDir::toNativeSeparators(destinationPath));
        return false;
    }

    return copyDirectory(QDir(sourcePath), destination);
}


} // namespace collectionmigration
} // namespace detail
} // namespace gt
