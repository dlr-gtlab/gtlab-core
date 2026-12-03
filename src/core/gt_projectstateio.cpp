/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_projectstateio.h"
#include "internal/gt_filesystem_p.h"
#include "internal/gt_projectstateio_p.h"
#include "internal/gt_projectlayout.h"

#include "gt_project.h"

#include <algorithm>
#include <utility>

namespace
{

const auto projectStateTag = QLatin1String("PROJECT-STATE");
const auto legacyProjectFilesTag = QLatin1String("PROJECTFILES");

QList<gt::detail::ProjectStateRegistration>&
registry()
{
    static QList<gt::detail::ProjectStateRegistration> entries;
    return entries;
}

} // namespace

bool
gt::detail::isProjectStateDirectoryPath(const QString& path)
{
    using namespace gt::project::detail;
    if (!gt::filesystem::isValidRelativeDirectory(path)) return false;

    const auto top = path.section(QLatin1Char('/'), 0, 0).toCaseFolded();
    return !top.startsWith(QLatin1String(".restore-")) &&
           top != QLatin1String(tasksDirectory) &&
           top != QLatin1String(backupDirectory) &&
           top != QLatin1String("post") &&
           top != QLatin1String("project.ini") &&
           top != QLatin1String("env.ini") &&
           top != gt::project::backUpMessageFileName().toCaseFolded() &&
           !top.endsWith(QLatin1Char('.') + GtProject::mainFileExtension()) &&
           !top.endsWith(QLatin1Char('.') + GtProject::moduleExtension());
}

bool
gt::detail::projectStateDirectoriesOverlap(const QString& a, const QString& b)
{
    const auto lhs = a.toCaseFolded();
    const auto rhs = b.toCaseFolded();
    return lhs == rhs || lhs.startsWith(rhs + QLatin1Char('/')) ||
           rhs.startsWith(lhs + QLatin1Char('/'));
}

bool
gt::registerProjectStateIO(const QString& moduleId, ProjectStateIO io)
{
    if (moduleId.trimmed().isEmpty() || !io.load || !io.save ||
        !gt::detail::isProjectStateDirectoryPath(io.relativeDirectory))
        return false;

    const auto& registrations = gt::detail::projectStateRegistrations();
    if (std::any_of(registrations.cbegin(), registrations.cend(),
                    [&io](const auto& entry) {
                        return gt::detail::projectStateDirectoriesOverlap(
                            io.relativeDirectory, entry.io.relativeDirectory);
                    }))
        return false;

    registry().append({moduleId, std::move(io)});
    return true;
}

const QList<gt::detail::ProjectStateRegistration>&
gt::detail::projectStateRegistrations()
{
    return registry();
}

gt::detail::ScopedProjectStateIORegistry::ScopedProjectStateIORegistry() :
    m_previous(std::move(registry()))
{
    registry().clear();
}

gt::detail::ScopedProjectStateIORegistry::~ScopedProjectStateIORegistry()
{
    registry() = std::move(m_previous);
}

std::optional<QList<gt::detail::ProjectStateDirectory>>
gt::detail::readProjectStateDirectories(const QDomElement& root)
{
    if (root.isNull() ||
        !root.firstChildElement(legacyProjectFilesTag).isNull())
        return std::nullopt;

    QList<ProjectStateDirectory> directories;
    const auto group = root.firstChildElement(projectStateTag);
    if (group.isNull()) return directories;
    if (group.hasAttributes() || !group.text().trimmed().isEmpty() ||
        !group.nextSiblingElement(projectStateTag).isNull())
        return std::nullopt;

    for (auto entry = group.firstChildElement(); !entry.isNull();
         entry = entry.nextSiblingElement())
    {
        const auto path = entry.attribute(QStringLiteral("path"));
        const auto module = entry.attribute(QStringLiteral("module"));
        if (entry.tagName() != QLatin1String("DIRECTORY") ||
            entry.attributes().count() != 2 || module.trimmed().isEmpty() ||
            !isProjectStateDirectoryPath(path) ||
            !entry.firstChildElement().isNull())
            return std::nullopt;

        if (std::any_of(directories.cbegin(), directories.cend(),
                        [&path](const auto& dir) {
                            return projectStateDirectoriesOverlap(
                                path, dir.relativeDirectory);
                        }))
            return std::nullopt;
        directories.append({module, path});
    }

    return directories;
}

void
gt::detail::writeProjectStateDirectories(
    QDomElement& root, QDomDocument& doc,
    const QList<ProjectStateDirectory>& dirs)
{
    if (dirs.isEmpty()) return;
    auto state = doc.createElement(projectStateTag);
    for (const auto& dir : dirs)
    {
        auto entry = doc.createElement(QStringLiteral("DIRECTORY"));
        entry.setAttribute(QStringLiteral("module"), dir.moduleId);
        entry.setAttribute(QStringLiteral("path"), dir.relativeDirectory);
        state.appendChild(entry);
    }
    root.appendChild(state);
}

void
gt::detail::preserveOpaqueProjectState(const QDomElement& source,
                                       QDomElement& target, QDomDocument& doc)
{
    for (auto group = source.firstChildElement(); !group.isNull();
         group = group.nextSiblingElement())
    {
        if (group.tagName() == projectStateTag ||
            group.tagName() == legacyProjectFilesTag)
            target.appendChild(doc.importNode(group, true));
    }
}
