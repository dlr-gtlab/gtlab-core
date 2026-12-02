/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_projectfiles.h"
#include "gt_filesystem.h"
#include "gt_project.h"
#include "internal/gt_projectlayout.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <iterator>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

namespace
{

const QLatin1String projectFilesTag("PROJECTFILES");
const QLatin1String directoryTag("MODULE-DATA-DIRECTORY");
const QLatin1String legacyDirectoryTag("DIRECTORY");
const QLatin1String suffixTag("SUFFIX");
const QLatin1String pathAttribute("path");
const QLatin1String moduleAttribute("module");
const QLatin1String legacyNameAttribute("name");

const QStringList&
coreProjectSuffixes()
{
    static const QStringList suffixes{
        QLatin1Char('.') + GtProject::mainFileExtension(),
        QLatin1Char('.') + GtProject::moduleExtension()};
    return suffixes;
}

bool
validProjectDataDirectory(const QString& path)
{
    using namespace gt::project::detail;
    if (!gt::filesystem::isValidRelativeDirectory(path)) return false;
    // The existing project backup enumerates visible directories.
    if (path.startsWith(QLatin1Char('.')) ||
        path.contains(QStringLiteral("/.")))
    {
        return false;
    }
    const auto topLevel = path.section(QLatin1Char('/'), 0, 0).toCaseFolded();
    if (topLevel == QLatin1String(tasksDirectory) ||
        topLevel == QLatin1String(backupDirectory))
    {
        return false;
    }
    const auto& suffixes = coreProjectSuffixes();
    return std::none_of(
        suffixes.cbegin(), suffixes.cend(),
        [&topLevel](const auto& suffix) { return topLevel.endsWith(suffix); });
}

QStringList
normalizedSuffixes(QStringList suffixes)
{
    suffixes.sort(Qt::CaseSensitive);
    suffixes.removeDuplicates();
    return suffixes;
}

bool
overlaps(const QString& left, const QString& right)
{
    const auto lhs = left.toCaseFolded();
    const auto rhs = right.toCaseFolded();
    return lhs == rhs || lhs.startsWith(rhs + QLatin1Char('/')) ||
           rhs.startsWith(lhs + QLatin1Char('/'));
}

QString
declaredPath(const QDomElement& element)
{
    if (element.tagName() == legacyDirectoryTag)
    {
        return element.attribute(legacyNameAttribute);
    }
    return element.attribute(pathAttribute);
}

struct DirectoryRule
{
    QString path;
    QString module;
    QStringList suffixes;
};

std::optional<DirectoryRule>
readRule(const QDomElement& element)
{
    const auto path = declaredPath(element);
    if (!validProjectDataDirectory(path)) return std::nullopt;

    if (element.tagName() == legacyDirectoryTag &&
        element.attributes().count() == 1 &&
        element.firstChildElement().isNull())
    {
        return DirectoryRule{path, {}, {}};
    }

    const auto module = element.attribute(moduleAttribute);
    if (element.tagName() != directoryTag ||
        element.attributes().count() != 2 || module.trimmed().isEmpty())
    {
        return std::nullopt;
    }

    QStringList suffixes;
    for (auto child = element.firstChildElement(); !child.isNull();
         child = child.nextSiblingElement())
    {
        const auto suffix = child.text();
        if (child.tagName() != suffixTag || child.hasAttributes() ||
            !child.firstChildElement().isNull() ||
            !gt::filesystem::isLiteralFileSuffix(suffix))
        {
            return std::nullopt;
        }
        suffixes.append(suffix);
    }
    return DirectoryRule{path, module, normalizedSuffixes(std::move(suffixes))};
}

QStringList
collectFiles(const QDir& projectDir, const DirectoryRule& rule)
{
    const auto entries = gt::filesystem::directoryEntriesWithoutLinks(
        QDir(projectDir.filePath(rule.path)), true);
    QStringList result;
    for (const auto& file : entries)
    {
        if (rule.suffixes.isEmpty() ||
            std::any_of(rule.suffixes.cbegin(), rule.suffixes.cend(),
                        [&file](const QString& suffix) {
                            return file.endsWith(suffix);
                        }))
        {
            result.append(rule.path + QLatin1Char('/') + file);
        }
    }
    return result;
}

const QRegularExpression&
coreProjectFilePattern()
{
    using namespace gt::project::detail;
    static const auto pattern = [] {
        QStringList suffixPatterns;
        std::transform(
            coreProjectSuffixes().cbegin(), coreProjectSuffixes().cend(),
            std::back_inserter(suffixPatterns), [](const QString& suffix) {
                return QRegularExpression::escape(suffix);
            });
        return QRegularExpression(
            QStringLiteral(R"(^[\w\s\-{}]+(?:%1)$|^%2/[\w\s\-{}\/]+%3$)")
                .arg(suffixPatterns.join(QLatin1Char('|')),
                     QRegularExpression::escape(QLatin1String(tasksDirectory)),
                     QRegularExpression::escape(QLatin1String(taskSuffix))));
    }();
    return pattern;
}

} // namespace

GtProjectFiles::GtProjectFiles(QString projectPath) :
    m_projectPath(std::move(projectPath))
{ }

bool
GtProjectFiles::registerProjectDataDirectory(const QString& moduleId,
                                             const QString& relativeDirectory,
                                             const QStringList& suffixes)
{
    if (moduleId.trimmed().isEmpty() ||
        !validProjectDataDirectory(relativeDirectory) ||
        !std::all_of(suffixes.cbegin(), suffixes.cend(),
                     gt::filesystem::isLiteralFileSuffix) ||
        !gt::filesystem::isSafeRelativeDirectory(QDir(m_projectPath),
                                                 relativeDirectory))
    {
        return false;
    }

    const auto normalized = normalizedSuffixes(suffixes);
    auto container = m_declarations.documentElement();
    if (container.isNull())
    {
        container = m_declarations.createElement(projectFilesTag);
        m_declarations.appendChild(container);
    }

    QDomElement legacy;
    bool alreadyRegistered = false;
    for (auto entry = container.firstChildElement(); !entry.isNull();
         entry = entry.nextSiblingElement())
    {
        const auto path = declaredPath(entry);
        if (path.isEmpty() || !overlaps(path, relativeDirectory)) continue;

        const auto rule = readRule(entry);
        if (!rule || rule->path != relativeDirectory || alreadyRegistered ||
            !legacy.isNull())
        {
            return false;
        }
        if (entry.tagName() == legacyDirectoryTag)
        {
            legacy = entry;
            continue;
        }
        if (rule->module != moduleId || rule->suffixes != normalized)
            return false;
        alreadyRegistered = true;
    }
    if (alreadyRegistered) return true;

    auto entry = m_declarations.createElement(directoryTag);
    entry.setAttribute(pathAttribute, relativeDirectory);
    entry.setAttribute(moduleAttribute, moduleId);
    for (const auto& suffix : normalized)
    {
        auto filter = m_declarations.createElement(suffixTag);
        filter.appendChild(m_declarations.createTextNode(suffix));
        entry.appendChild(filter);
    }
    if (legacy.isNull())
        container.appendChild(entry);
    else
        container.replaceChild(entry, legacy);
    return true;
}

void
GtProjectFiles::read(const QDomElement& projectRoot)
{
    m_declarations.clear();
    const auto container = projectRoot.firstChildElement(projectFilesTag);
    if (!container.isNull())
    {
        m_declarations.appendChild(m_declarations.importNode(container, true));
    }
}

void
GtProjectFiles::write(QDomElement& projectRoot, QDomDocument& document) const
{
    const auto container = m_declarations.documentElement();
    if (!container.isNull())
    {
        projectRoot.appendChild(document.importNode(container, true));
    }
}

QStringList
GtProjectFiles::managedFiles(const QDir& projectDir) const
{
    auto files = gt::filesystem::directoryEntriesWithoutLinks(
        projectDir, true, coreProjectFilePattern());
    const auto container = m_declarations.documentElement();
    for (auto entry = container.firstChildElement(); !entry.isNull();
         entry = entry.nextSiblingElement())
    {
        const auto rule = readRule(entry);
        if (!rule ||
            !gt::filesystem::isSafeRelativeDirectory(projectDir, rule->path))
            continue;

        // A conflicting declaration provides no unambiguous removal rule.
        bool conflict = false;
        for (auto other = container.firstChildElement(); !other.isNull();
             other = other.nextSiblingElement())
        {
            const auto path = declaredPath(other);
            if (entry != other && !path.isEmpty() && overlaps(rule->path, path))
            {
                conflict = true;
                break;
            }
        }
        if (conflict) continue;

        files.append(collectFiles(projectDir, *rule));
    }
    return files;
}

bool
GtProjectFiles::copyUnclaimedData(const GtProjectFiles& source)
{
    const auto original = source.m_declarations.documentElement();
    if (original.isNull()) return true;

    auto container = m_declarations.documentElement();
    if (container.isNull())
    {
        container = m_declarations.createElement(projectFilesTag);
        m_declarations.appendChild(container);
    }

    const QDir from(source.m_projectPath);
    const QDir to(m_projectPath);
    for (auto entry = original.firstChildElement(); !entry.isNull();
         entry = entry.nextSiblingElement())
    {
        const auto path = declaredPath(entry);
        bool incompatible = false;
        const auto existingEntries = container.childNodes();
        std::vector<int> existingEntryIndices(existingEntries.count());
        std::iota(existingEntryIndices.begin(), existingEntryIndices.end(), 0);
        const auto hasExistingRule = std::any_of(
            existingEntryIndices.cbegin(), existingEntryIndices.cend(),
            [this, &existingEntries, &entry, &path, &incompatible](int index) {
                const auto existing = existingEntries.item(index).toElement();
                const auto existingPath = declaredPath(existing);
                if (existing.isNull() || existingPath.isEmpty() ||
                    !overlaps(path, existingPath))
                {
                    return false;
                }

                const auto previous = readRule(entry);
                const auto rule = readRule(existing);
                incompatible = !previous || !rule ||
                               previous->path != rule->path ||
                               (!previous->module.isEmpty() &&
                                previous->module != rule->module);
                return true;
            });
        if (hasExistingRule)
        {
            if (incompatible) return false;
            continue;
        }

        // A missing handler cannot write its data into the duplicate. Copy
        // the saved files matched by its declaration and preserve the XML.
        if (const auto rule = readRule(entry))
        {
            if (!gt::filesystem::isSafeRelativeDirectory(from, path))
                return false;
            const auto files = collectFiles(from, *rule);
            const auto copiedAllFiles = std::all_of(
                files.cbegin(), files.cend(), [&from, &to](const auto& file) {
                    const auto relativeParent = QFileInfo(file).path();
                    return gt::filesystem::isSafeRelativeDirectory(
                               to, relativeParent) &&
                           to.mkpath(relativeParent) &&
                           QFile::copy(from.filePath(file), to.filePath(file));
                });
            if (!copiedAllFiles) return false;
        }
        container.appendChild(m_declarations.importNode(entry, true));
    }
    return true;
}
