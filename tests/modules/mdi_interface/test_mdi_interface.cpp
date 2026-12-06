/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: test_mdi_interface
 *
 * Created on: 12.08.2020
 * Author: M. Bröcker
 */

#include "test_mdi_package.h"
#include "test_mdi_data.h"
#include "test_mdi_packageui.h"
#include "test_mdi_dockwidget.h"
#include "test_mdi_viewer.h"


#include "test_mdi_interface.h"

#include "gt_object.h"
#include "gt_processdockextensions.h"

#include <QLabel>
#include <QPointer>
#include <QVBoxLayout>

namespace
{

QString
targetDescription(const QString& action, GtObject* target)
{
    if (!target)
    {
        return action + QStringLiteral(" target: <null>");
    }

    return action + QStringLiteral(" target: ") + target->objectName() +
           QStringLiteral(" (") + target->metaObject()->className() +
           QStringLiteral(")");
}

class TestProcessDockPage : public GtProcessDockPage
{
public:
    TestProcessDockPage()
    {
        auto* layout = new QVBoxLayout(this);
        layout->addWidget(new QLabel(tr("Test Process-Dock extension"), this));

        m_targetLabel = new QLabel(tr("No action selected"), this);
        layout->addWidget(m_targetLabel);
    }

    QString pageId() const override
    {
        return QStringLiteral("test-mdi-interface-page");
    }

    QString title() const override
    {
        return QStringLiteral("Test MDI Interface");
    }

    void setTarget(const QString& action, GtObject* target)
    {
        m_targetLabel->setText(targetDescription(action, target));
    }

private:
    QLabel* m_targetLabel;
};

QPointer<TestProcessDockPage> processDockPage;

} // namespace

GtVersionNumber
TestMdiInterface::version() const
{
    return GtVersionNumber(1, 2, 3);
}

QString
TestMdiInterface::description() const
{
    return "Test Mdi Interface";
}

void
TestMdiInterface::init()
{
    gt::gui::registerProcessDockPage(this, [] {
        auto* page = new TestProcessDockPage;
        processDockPage = page;
        return page;
    });

    gt::gui::registerProcessAddAction(
        this,
        GtObjectUIAction(QStringLiteral("Show Add Target"),
                         GtObjectUIAction::InvokableActionMethod(
                             [this](QObject* callbackOwner, GtObject* target) {
                                 if (callbackOwner == this && processDockPage)
                                 {
                                     processDockPage->setTarget(
                                         QStringLiteral("Add"), target);
                                 }
                             })));

    gt::gui::registerProcessContextAction(
        this, GtObjectUIAction(
                  QStringLiteral("Show Context Target"),
                  GtObjectUIAction::InvokableActionMethod(
                      [this](QObject* callbackOwner, GtObject* target) {
                          if (callbackOwner == this && processDockPage)
                          {
                              processDockPage->setTarget(
                                  QStringLiteral("Context"), target);
                              emit processDockPage->activationRequested();
                          }
                      })));
}

///gtdatamodelinterface
///generated

QList<QMetaObject>
TestMdiInterface::data()
{
    QList<QMetaObject> metaData;

    metaData << GT_METADATA(TestMdiData);

    return metaData;
}

QMetaObject
TestMdiInterface::package()
{
    return GT_METADATA(TestMdiPackage);
}

bool
TestMdiInterface::standAlone()
{
    return true;
}

QList<QMetaObject>
TestMdiInterface::mdiItems()
{
    QList<QMetaObject> retval;

    retval << GT_METADATA(TestMdiViewer);

    return retval;
}

QList<QMetaObject>
TestMdiInterface::dockWidgets()
{
    QList<QMetaObject> retval;

    retval << GT_METADATA(TestMdiDockWidget);

    return retval;
}

QMap<const char*, QMetaObject>
TestMdiInterface::uiItems()
{
    QMap<const char*, QMetaObject> retval;

    retval.insert(GT_CLASSNAME(TestMdiPackage), GT_METADATA(TestMdiPackageUI));

    return retval;
}
