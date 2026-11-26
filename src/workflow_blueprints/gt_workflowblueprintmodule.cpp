/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprintcatalog.h"
#include "gt_blueprintpage.h"

#include "gt_moduleinterface.h"
#include "gt_objectfactory.h"
#include "gt_processdockextensions.h"
#include "gt_projectfileextension.h"
#include "gt_task.h"
#include "gt_taskgroup.h"

#include <QDir>

namespace gt::blueprints
{
class Module : public QObject, public GtModuleInterface
{
    Q_OBJECT
    GT_MODULE()

public:
    GtVersionNumber version() override
    {
        return {1, 0, 0};
    }

    QString description() const override
    {
        return tr("Reusable workflow blueprints");
    }

    void init() override
    {
        gtObjectFactory->registerClass(Catalog::staticMetaObject, ident());
        gt::registerProjectFileExtension(this,
            {QStringLiteral("blueprints"), &Catalog::load,
             [](const GtObject& object, const QDir& path) {
                 const auto* catalog = qobject_cast<const Catalog*>(&object);
                 return catalog && catalog->save(path);
             }});

        gt::gui::registerProcessDockPage(this, [this] {
            m_page = new Page;
            return m_page.data();
        });

        gt::gui::registerProcessTaskPresentation(this, {
            tr("Blueprint Instance"),
            [](const GtTask& task) { return instanceOrigin(task).has_value(); },
            [this](GtTask& task, QWidget* parent) {
                return m_page ? m_page->createInstanceProperties(task, parent) : nullptr;
            },
            [this](GtTask& task) { if (m_page) m_page->configure(&task); }
        });

        GtObjectUIAction create(tr("Create Blueprint…"), [this](GtObject* target) {
            if (m_page) m_page->createFromTask(qobject_cast<GtTask*>(target));
        });
        create.setVisibilityMethod([this](GtObject* target) {
            return m_page && m_page->canCreateFrom(qobject_cast<GtTask*>(target));
        });
        gt::gui::registerProcessContextAction(this, std::move(create));

        GtObjectUIAction configure(tr("Configure Blueprint Inputs…"), [this](GtObject* target) {
            if (m_page) m_page->configure(qobject_cast<GtTask*>(target));
        });
        configure.setVisibilityMethod([this](GtObject* target) {
            return m_page && m_page->canConfigure(qobject_cast<GtTask*>(target));
        });
        gt::gui::registerProcessContextAction(this, std::move(configure));

        GtObjectUIAction inspect(tr("Inspect Blueprint Workflow…"), [this](GtObject* target) {
            if (m_page) m_page->inspect(qobject_cast<GtTask*>(target));
        });
        inspect.setVisibilityMethod([](GtObject* target) {
            const auto* task = qobject_cast<GtTask*>(target);
            return task && instanceOrigin(*task).has_value();
        });
        gt::gui::registerProcessContextAction(this, std::move(inspect));

        GtObjectUIAction add(tr("Blueprint…"), [this](GtObject* target) {
            if (m_page) m_page->chooseBlueprint(qobject_cast<GtTaskGroup*>(target));
        });
        add.setVisibilityMethod([this](GtObject* target) {
            return qobject_cast<GtTaskGroup*>(target) && m_page && m_page->hasDefinitions();
        });
        gt::gui::registerProcessAddAction(this, std::move(add));
    }

private:
    QPointer<Page> m_page;
};
}

#include "gt_workflowblueprintmodule.moc"
