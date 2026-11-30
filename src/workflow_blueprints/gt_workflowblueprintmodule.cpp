/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprintcatalog.h"
#include "gt_blueprinticons.h"
#include "gt_blueprintpage.h"
#include "gt_blueprinttask.h"

#include "gt_mdiinterface.h"
#include "gt_moduleinterface.h"
#include "gt_objectfactory.h"
#include "gt_processdockextensions.h"
#include "gt_processinterface.h"
#include "gt_projectfileextension.h"
#include "gt_task.h"
#include "gt_taskgroup.h"

#include <QDir>

namespace gt::blueprints
{
class BlueprintTaskUI : public GtObjectUI
{
    Q_OBJECT

public:
    Q_INVOKABLE BlueprintTaskUI() = default;

    QIcon icon(GtObject* object) const override
    {
        const auto* task = qobject_cast<const BlueprintTask*>(object);
        return blueprintIcon(task ? task->iconId() : QString{});
    }
};

class Module : public QObject,
               public GtModuleInterface,
               public GtProcessInterface,
               public GtMdiInterface
{
    Q_OBJECT
    GT_MODULE()
    Q_INTERFACES(GtProcessInterface GtMdiInterface)

public:
    GtVersionNumber version() override
    {
        return {1, 0, 0};
    }

    QString description() const override
    {
        return tr("Reusable workflow blueprints");
    }

    QList<GtTaskData> tasks() override
    {
        auto data = GtTaskDataImpl::newTaskData(BlueprintTask::staticMetaObject);
        data->id = tr("Blueprint Task");
        data->version = version();
        data->status = GtTaskDataImpl::PROTOTYPE;
        return {data};
    }

    QMap<const char*, QMetaObject> uiItems() override
    {
        return {{GT_CLASSNAME(BlueprintTask), GT_METADATA(BlueprintTaskUI)}};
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
            return qobject_cast<BlueprintTask*>(target) != nullptr;
        });
        gt::gui::registerProcessContextAction(this, std::move(inspect));

        gt::gui::registerProcessTaskChoices(this, tr("From Blueprint"),
            [this](GtTaskGroup& group) {
                return m_page ? m_page->taskChoices(group)
                              : QList<gt::gui::ProcessTaskChoice>{};
            }, tr("Blueprints"));
    }

private:
    QPointer<Page> m_page;
};
}

#include "gt_workflowblueprintmodule.moc"
