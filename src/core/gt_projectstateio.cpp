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

#include <utility>

namespace
{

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

    for (const auto& entry : gt::detail::projectStateRegistrations())
    {
        if (gt::detail::projectStateDirectoriesOverlap(
                io.relativeDirectory, entry.io.relativeDirectory))
            return false;
    }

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

QList<gt::detail::ProjectStateDirectory>
gt::detail::readProjectStateDirectories(const QDomElement& root)
{
    QList<ProjectStateDirectory> directories;
    for (auto group = root.firstChildElement(); !group.isNull();
         group = group.nextSiblingElement())
    {
        const bool legacy = group.tagName() == QLatin1String("PROJECTFILES");
        if (!legacy && group.tagName() != QLatin1String("PROJECT-STATE"))
            continue;

        const bool opaque =
            group.hasAttributes() || (!group.text().trimmed().isEmpty() &&
                                      group.firstChildElement().isNull());
        if (opaque && group.firstChildElement().isNull())
            directories.append({{}, {}, false, {}, group});

        for (auto entry = group.firstChildElement(); !entry.isNull();
             entry = entry.nextSiblingElement())
        {
            const bool legacyName =
                legacy && entry.tagName() == QLatin1String("DIRECTORY");
            const auto directory = entry.attribute(
                legacyName ? QStringLiteral("name") : QStringLiteral("path"));
            const auto module = entry.attribute(QStringLiteral("module"));
            const auto expectedTag =
                legacy ? QLatin1String("MODULE-DATA-DIRECTORY")
                       : QLatin1String("DIRECTORY");
            const bool valid =
                !opaque && isProjectStateDirectoryPath(directory) &&
                entry.text().trimmed().isEmpty() &&
                entry.firstChildElement().isNull() &&
                ((legacyName && entry.attributes().count() == 1) ||
                 (entry.tagName() == expectedTag &&
                  entry.attributes().count() == 2 &&
                  !module.trimmed().isEmpty()));
            directories.append({module, directory, valid, entry, group});
        }
    }

    return directories;
}

void
gt::detail::writeProjectStateDirectories(
    QDomElement& root, QDomDocument& doc,
    const QList<ProjectStateDirectory>& dirs)
{
    auto state = doc.createElement(QStringLiteral("PROJECT-STATE"));
    auto legacy = doc.createElement(QStringLiteral("PROJECTFILES"));
    QList<QDomElement> opaqueGroups;
    for (const auto& dir : dirs)
    {
        if (dir.container.hasAttributes() ||
            (dir.declaration.isNull() && !dir.container.isNull()))
        {
            if (!opaqueGroups.contains(dir.container))
            {
                root.appendChild(doc.importNode(dir.container, true));
                opaqueGroups.append(dir.container);
            }
        }
        else if (dir.valid && !dir.moduleId.isEmpty())
        {
            auto entry = doc.createElement(QStringLiteral("DIRECTORY"));
            entry.setAttribute(QStringLiteral("module"), dir.moduleId);
            entry.setAttribute(QStringLiteral("path"), dir.relativeDirectory);
            state.appendChild(entry);
        }
        else if (dir.container.tagName() == QLatin1String("PROJECTFILES"))
        {
            legacy.appendChild(doc.importNode(dir.declaration, true));
        }
        else
        {
            state.appendChild(doc.importNode(dir.declaration, true));
        }
    }
    if (state.hasChildNodes()) root.appendChild(state);
    if (legacy.hasChildNodes()) root.appendChild(legacy);
}
