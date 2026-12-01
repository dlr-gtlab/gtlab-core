/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 7.6.2023
 *  Author: Marius Bröcker (AT-TWK)
 *  E-Mail: marius.broecker@dlr.de
 */

#include "gtest/gtest.h"

#include "test_gt_object.h"
#include "gt_objectlinkproperty.h"
#include "gt_objectfactory.h"
#include "gt_labeldata.h"
#include "gt_objectmemento.h"
#include "gt_objectuuidmap.h"

struct TestFactory : public GtAbstractObjectFactory
{
    TestFactory()
    {
        registerClass(GT_METADATA(GtObject), QStringLiteral("UnitTest"));
        registerClass(GT_METADATA(GtObjectGroup), QStringLiteral("UnitTest"));
        registerClass(GT_METADATA(TestSpecialGtObject),
                      QStringLiteral("UnitTest"));
    }
};

enum PARAMETER
{
    // set object attribute of property
    WITH_OBJECT,
    // (see issue #587) do not set object attribute of property (i.e. use nullptr)
    WITH_NULLPTR
};

struct TestObjectLinkProperty : public testing::Test
{
    TestFactory factory;
};

struct TestObjectLinkPropertyParametric : public testing::TestWithParam<PARAMETER>
{
    TestFactory factory;
};

TEST_P(TestObjectLinkPropertyParametric, isAllowed)
{
    PARAMETER param = GetParam();

    GtObject myObject;
    myObject.setFactory(&factory);
    GtObjectLinkProperty prop{
        "my_id",
        "my_name",
        "my_brief",
        {},
        (param == WITH_OBJECT) ? &myObject : nullptr,
        QStringList{},
        false
    };

    TestSpecialGtObject o;
    GtLabelData l;
    // not allowed classes set
    EXPECT_FALSE(prop.isAllowed(o));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(TestSpecialGtObject)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtLabelData)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObjectGroup)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObject)));

    prop.setAllowedClasses(QStringList{
        GT_CLASSNAME(TestSpecialGtObject)
    });

    EXPECT_TRUE(prop.isAllowed(o));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(TestSpecialGtObject)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtLabelData)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObjectGroup)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObject)));

    prop.setAllowedClasses(
        prop.allowedClasses() + QStringList{
                                    GT_CLASSNAME(GtObjectGroup)
                                });

    EXPECT_TRUE(prop.isAllowed(o));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(TestSpecialGtObject)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtLabelData)));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(GtObjectGroup)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObject)));
}

TEST_P(TestObjectLinkPropertyParametric, isAllowed_with_super_classes)
{
    PARAMETER param = GetParam();

    GtObject myObject;
    myObject.setFactory(&factory);
    GtObjectLinkProperty prop{
        "my_id",
        "my_name",
        "my_brief",
        {},
        (param == WITH_OBJECT) ? &myObject : nullptr,
        QStringList{},
        true
    };

    TestSpecialGtObject o;
    GtLabelData l;

    bool wasRegistered = gtObjectFactory->knownClass(o.metaObject()->className());
    if (!wasRegistered)
        gtObjectFactory->registerClass(*o.metaObject(),
                                       QStringLiteral("UnitTest"));

    auto cleanup = gt::finally([&](){
        if (!wasRegistered) gtObjectFactory->unregisterClass(*o.metaObject());
    });

    Q_UNUSED(cleanup);

    // not allowed classes set
    EXPECT_FALSE(prop.isAllowed(o));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(TestSpecialGtObject)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtLabelData)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObjectGroup)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObject)));

    prop.setAllowedClasses(QStringList{
        GT_CLASSNAME(TestSpecialGtObject)
    });

    EXPECT_TRUE(prop.isAllowed(o));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(TestSpecialGtObject)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtLabelData)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObjectGroup)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObject)));

    prop.setAllowedClasses(QStringList{
        GT_CLASSNAME(GtObjectGroup)
    });

    // is derived of object group
    EXPECT_TRUE(prop.isAllowed(o));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(TestSpecialGtObject)));
    // while GtLabelData is not part of our factory, it is registered in
    // GtObjectFactory which is used as a backup
    ASSERT_TRUE(gtObjectFactory->knownClass(GT_CLASSNAME(GtLabelData)));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(GtLabelData)));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(GtObjectGroup)));
    EXPECT_FALSE(prop.isAllowed(GT_CLASSNAME(GtObject)));

    prop.setAllowedClasses(QStringList{
        GT_CLASSNAME(GtObject)
    });

    EXPECT_TRUE(prop.isAllowed(o));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(TestSpecialGtObject)));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(GtLabelData)));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(GtObjectGroup)));
    EXPECT_TRUE(prop.isAllowed(GT_CLASSNAME(GtObject)));
}

INSTANTIATE_TEST_SUITE_P(ParamSet,
                         TestObjectLinkPropertyParametric,
                         ::testing::Values(PARAMETER::WITH_OBJECT,
                                           PARAMETER::WITH_NULLPTR)
                         );

TEST_F(TestObjectLinkProperty, setAllowedClasses_clears_linked_object)
{
    GtObject myObject;
    myObject.setFactory(&factory);

    GtObjectLinkProperty prop{
        "my_id",
        "my_name",
        "my_brief",
        {},
        &myObject,
        QStringList{
            GT_CLASSNAME(TestSpecialGtObject)
        }
    };

    auto* o = new TestSpecialGtObject;
    myObject.appendChild(o);

    // set linked object
    prop.setVal(o->uuid());

    EXPECT_EQ(prop.linkedObject(), o);

    // removing the classname from the list should reset the linked object
    prop.setAllowedClasses(QStringList{
    });

    EXPECT_EQ(prop.linkedObject(), nullptr);
    EXPECT_TRUE(prop.linkedObjectUUID().isEmpty());
}

TEST_F(TestObjectLinkProperty, canConnect)
{
    GtObjectLinkProperty prop1{
        "my_id", "my_name", "my_brief",
        {},      nullptr,   QStringList{GT_CLASSNAME(GtObjectGroup)},
        false};

    GtObjectLinkProperty prop2{
        "my_id2", "my_name2", "my_brief2",
        {},       nullptr,    QStringList{GT_CLASSNAME(GtLabelData)},
        false};

    GtObjectLinkProperty prop3{
        "my_id3",
        "my_name3",
        "my_brief3",
        {},
        nullptr,
        QStringList{GT_CLASSNAME(GtLabelData), GT_CLASSNAME(GtObjectGroup)},
        false};

    ASSERT_FALSE(prop1.canConnect(prop2));
    ASSERT_TRUE(prop2.canConnect(prop3));
    ASSERT_TRUE(prop1.canConnect(prop3));
}

TEST_F(TestObjectLinkProperty, dynamicLinkRestoresOwnerAndClassRulesFromXml)
{
    const auto id = QStringLiteral("runtimeLink");
    const auto typeId = QStringLiteral("gtlab.core.object-link");
    const QStringList allowed{GT_CLASSNAME(GtObjectGroup)};

    for (bool allowSubclasses : {false, true})
    {
        SCOPED_TRACE(allowSubclasses);
        GtObjectGroup root;
        auto* owner = new GtObjectGroup;
        auto* target = new GtLabelData;
        ASSERT_TRUE(root.appendChild(owner));
        ASSERT_TRUE(root.appendChild(target));

        auto link = std::make_unique<GtObjectLinkProperty>(
            id, id, QString{}, target->uuid(), nullptr, allowed,
            allowSubclasses);
        ASSERT_EQ(gtObjectFactory->propertyTypeId(*link), typeId);
        auto* attached = link.get();
        ASSERT_TRUE(owner->addDynamicProperty(std::move(link)));
        EXPECT_EQ(attached->propertyFactoryTypeId(), typeId);
        EXPECT_EQ(attached->object(), owner);
        EXPECT_EQ(attached->linkedObject(), target);

        GtObjectMemento snapshot(root.toMemento().toByteArray());
        const auto restored =
            snapshot.restore_unique<GtObjectGroup>(gtObjectFactory);
        ASSERT_TRUE(restored);
        auto* restoredOwner = restored->getObjectByUuid(owner->uuid());
        auto* restoredTarget = restored->getObjectByUuid(target->uuid());
        ASSERT_NE(restoredOwner, nullptr);
        ASSERT_NE(restoredTarget, nullptr);
        const auto* restoredLink = qobject_cast<const GtObjectLinkProperty*>(
            restoredOwner->findProperty(id));
        ASSERT_NE(restoredLink, nullptr);
        EXPECT_EQ(restoredLink->object(), restoredOwner);
        EXPECT_EQ(restoredLink->linkedObjectUUID(), target->uuid());
        EXPECT_EQ(restoredLink->allowedClasses(), allowed);
        EXPECT_EQ(restoredLink->linkFromSuperClass(), allowSubclasses);
        EXPECT_EQ(restoredLink->isAllowed(*restoredTarget), allowSubclasses);

        GtObjectLinkProperty staticLink(id, id, {}, restoredTarget->uuid(),
                                        restoredOwner, allowed,
                                        allowSubclasses);
        EXPECT_EQ(staticLink.linkedObject(), restoredTarget);
        EXPECT_EQ(restoredLink->linkedObject(), staticLink.linkedObject());
        EXPECT_EQ(restoredLink->linkedObject(restored.get()), restoredTarget);
    }
}

TEST_F(TestObjectLinkProperty, invalidConfigurationLeavesPropertyUnchanged)
{
    const auto id = QStringLiteral("runtimeLink");
    const auto classesKey = QStringLiteral("allowedClasses");
    const auto policyKey = QStringLiteral("linkFromSuperClasses");
    GtObjectLinkProperty link(id, id, {}, QStringLiteral("target"), nullptr,
                              {GT_CLASSNAME(GtObjectGroup)}, true);
    const auto configuration = link.configuration();
    const auto uuid = link.linkedObjectUUID();
    int changes = 0;
    QObject::connect(&link, &GtAbstractProperty::changed, &link,
                     [&changes]() { ++changes; });

    const QList<gt::PropertyConfiguration> invalidConfigurations{
        {{classesKey, QVariantList{}}},
        {{classesKey, QVariantList{}},
         {policyKey, false},
         {QStringLiteral("extra"), false}},
        {{classesKey, QStringList{}}, {policyKey, false}},
        {{classesKey, QVariantList{}}, {policyKey, 0}},
        {{classesKey, QVariantList{QStringLiteral("ValidClass"), false}},
         {policyKey, false}},
    };
    for (const auto& invalid : invalidConfigurations)
    {
        EXPECT_FALSE(link.applyConfiguration(invalid));
        EXPECT_EQ(link.configuration(), configuration);
        EXPECT_EQ(link.linkedObjectUUID(), uuid);
    }
    EXPECT_EQ(changes, 0);
}

TEST_F(TestObjectLinkProperty, attachedConfigurationChangesAreTracked)
{
    const auto id = QStringLiteral("runtimeLink");
    GtObjectGroup owner;
    auto* target = new GtLabelData;
    ASSERT_TRUE(owner.appendChild(target));
    auto link = std::make_unique<GtObjectLinkProperty>(
        id, id, QString{}, target->uuid(), nullptr,
        QStringList{GT_CLASSNAME(GtObjectGroup)}, true);
    auto* attached = link.get();
    ASSERT_TRUE(owner.addDynamicProperty(std::move(link)));
    owner.acceptChanges();

    int changes = 0;
    QObject::connect(attached, &GtAbstractProperty::changed, &owner,
                     [&changes]() { ++changes; });
    auto config = attached->configuration();
    ASSERT_TRUE(attached->applyConfiguration(config));
    EXPECT_EQ(changes, 0);
    EXPECT_FALSE(owner.hasChanges());

    attached->setAllowedClasses(
        {GT_CLASSNAME(GtObjectGroup), GT_CLASSNAME(GtObject)});
    EXPECT_EQ(changes, 1);
    EXPECT_TRUE(owner.hasChanges());
    EXPECT_EQ(attached->linkedObjectUUID(), target->uuid());

    owner.acceptChanges();
    config = attached->configuration();
    config.insert(QStringLiteral("linkFromSuperClasses"), false);
    ASSERT_TRUE(attached->applyConfiguration(config));
    EXPECT_EQ(changes, 2);
    EXPECT_TRUE(owner.hasChanges());
    EXPECT_TRUE(attached->linkedObjectUUID().isEmpty());

    const GtObjectMemento snapshot(owner.toMemento().toByteArray());
    ASSERT_EQ(snapshot.dynamicProperties.size(), 1);
    EXPECT_EQ(snapshot.dynamicProperties.front().configuration, config);
    EXPECT_TRUE(snapshot.dynamicProperties.front()
                    .propertyData.data()
                    .toString()
                    .isEmpty());
}

TEST_F(TestObjectLinkProperty, copyPreservesStaticAndDynamicLinkUuids)
{
    const auto staticId = QStringLiteral("linkProp");
    const auto dynamicId = QStringLiteral("runtimeLink");

    GtObjectGroup root;
    auto* source = new TestSpecialGtObject;
    source->setFactory(&factory);
    ASSERT_TRUE(root.appendChild(source));
    auto* target = new GtObjectGroup;
    ASSERT_TRUE(source->appendChild(target));
    source->setLink(target->uuid());
    ASSERT_TRUE(
        source->addDynamicProperty(std::make_unique<GtObjectLinkProperty>(
            dynamicId, dynamicId, QString{}, target->uuid(), nullptr,
            QStringList{GT_CLASSNAME(GtObjectGroup)})));

    GtObjectUUIDMap uuidMap;
    std::unique_ptr<GtObject> mappedCopy(source->copy(uuidMap));
    ASSERT_TRUE(mappedCopy);
    const auto copiedTargetUuid = uuidMap.copiedUuid(target->uuid());
    EXPECT_NE(copiedTargetUuid, target->uuid());
    ASSERT_NE(mappedCopy->getObjectByUuid(copiedTargetUuid), nullptr);
    std::unique_ptr<GtObject> copy(source->copy());
    ASSERT_TRUE(copy);

    for (auto* object : {mappedCopy.get(), copy.get()})
    {
        const auto* staticLink = qobject_cast<const GtObjectLinkProperty*>(
            object->findProperty(staticId));
        const auto* dynamicLink = qobject_cast<const GtObjectLinkProperty*>(
            object->findProperty(dynamicId));
        ASSERT_NE(staticLink, nullptr);
        ASSERT_NE(dynamicLink, nullptr);
        EXPECT_EQ(staticLink->linkedObjectUUID(), target->uuid());
        EXPECT_EQ(dynamicLink->linkedObjectUUID(), target->uuid());
        EXPECT_EQ(staticLink->linkedObject(), nullptr);
        EXPECT_EQ(dynamicLink->linkedObject(), nullptr);
        EXPECT_EQ(staticLink->linkedObject(&root), target);
        EXPECT_EQ(dynamicLink->linkedObject(&root), target);
    }
}
