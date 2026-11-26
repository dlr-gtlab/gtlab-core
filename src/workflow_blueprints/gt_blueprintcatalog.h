/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_BLUEPRINTCATALOG_H
#define GT_BLUEPRINTCATALOG_H

#include "gt_workflowblueprint.h"

#include "gt_object.h"
#include "gt_stringproperty.h"

#include <QMap>
#include <QStringList>

class QDir;

namespace gt::blueprints
{
struct Origin
{
    QString definition;
    QString revision;
    QString name;
    QList<Input> inputs;
};

class Catalog : public GtObject
{
    Q_OBJECT

public:
    Q_INVOKABLE Catalog();

    static std::unique_ptr<Catalog> load(const QDir& directory);
    bool save(const QDir& directory) const;

    QList<Definition> definitions() const;
    std::optional<Definition> definition(const QString& id) const;
    void put(const Definition& definition);
    void remove(const QString& id);
    bool moveBlueprint(const QString& id, const QStringList& category);
    bool renameCategory(const QStringList& category, const QString& name, QString& error);
    QStringList unavailableFiles() const;

    bool canRecordOrigin() const;
    std::optional<Origin> origin(const QString& taskUuid) const;
    void recordOrigin(const QString& taskUuid, const Origin& origin);
    void removeOrigin(const QString& taskUuid);

private:
    GtStringProperty m_definitions;
    GtStringProperty m_origins;
    QStringList m_unavailable;
    bool m_originsReadable = true;
    mutable QMap<QString, QByteArray> m_lastSaved;
};

bool writeFile(const QString& path, const QByteArray& data, QString& error);
QStringList categoryPath(const QString& category);
}

#endif
