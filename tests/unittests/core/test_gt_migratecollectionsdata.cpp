/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gtest/gtest.h"

#include "gt_migratecollectionsdata.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

using gt::detail::collectionmigration::migrateCollections;

namespace
{

const auto itemPath = QStringLiteral("group/item/index.json");

QString
destinationPath(const QDir& root)
{
    return root.filePath(QStringLiteral("destination/collections"));
}

class CollectionMigrationTest : public testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE(directory.isValid());
        const QDir root(directory.path());
        oldPath = root.filePath(QStringLiteral("Collections"));
        newPath = destinationPath(root);
    }

    static void writeFile(const QString& base, const QString& path,
                          const QByteArray& contents)
    {
        QFile file(QDir(base).filePath(path));
        ASSERT_TRUE(QDir().mkpath(QFileInfo(file).absolutePath()));
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(contents.size(), file.write(contents));
    }

    static void expectContents(const QString& base, const QString& path,
                               const QByteArray& contents)
    {
        QFile file(QDir(base).filePath(path));
        ASSERT_TRUE(file.open(QIODevice::ReadOnly));
        EXPECT_EQ(contents, file.readAll());
    }

    QTemporaryDir directory;
    QString oldPath;
    QString newPath;
};

} // namespace

TEST_F(CollectionMigrationTest, CopiesToMissingDestinationAndKeepsOriginal)
{
    const auto hiddenFile =
        QStringLiteral(".hidden-collection/item/index.json");
    ASSERT_NO_FATAL_FAILURE(writeFile(oldPath, itemPath, "original"));
    ASSERT_NO_FATAL_FAILURE(writeFile(oldPath, hiddenFile, "hidden"));
    ASSERT_FALSE(QDir(newPath).exists());

    ASSERT_TRUE(migrateCollections(oldPath, newPath));

    expectContents(newPath, itemPath, "original");
    expectContents(newPath, hiddenFile, "hidden");
    expectContents(oldPath, itemPath, "original");
}

#ifdef Q_OS_UNIX
TEST_F(CollectionMigrationTest, CopiesRemainingFilesAfterPartialFailure)
{
    const auto first = QStringLiteral("group/a.txt");
    const auto blocked = QStringLiteral("group/b.txt");
    const auto last = QStringLiteral("group/c.txt");
    ASSERT_NO_FATAL_FAILURE(writeFile(oldPath, first, "first"));
    ASSERT_NO_FATAL_FAILURE(writeFile(oldPath, last, "last"));

    const QDir source(oldPath);
    ASSERT_TRUE(QFile::link(source.filePath(first), source.filePath(blocked)));

    EXPECT_FALSE(migrateCollections(oldPath, newPath));

    expectContents(newPath, first, "first");
    expectContents(newPath, last, "last");
    EXPECT_FALSE(QFileInfo::exists(QDir(newPath).filePath(blocked)));
    EXPECT_TRUE(QFileInfo(source.filePath(blocked)).isSymLink());
    expectContents(oldPath, first, "first");
    expectContents(oldPath, last, "last");
}
#endif
