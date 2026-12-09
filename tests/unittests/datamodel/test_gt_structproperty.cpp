/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: test_gt_structproperty
 *
 *  Author: Martin Siggel (AT-TW)
 *  Tel.: +49 2203 601 2264
 */

#include "gtest/gtest.h"
#include "test_propertycontainerobject.h"

#include <QVariant>
#include <memory>
#include <algorithm>

#include "gt_propertystructcontainer.h"
#include "gt_doubleproperty.h"
#include "gt_objectmemento.h"
#include "gt_xmlutilities.h"
#include "gt_objectmementodiff.h"
#include "gt_objectfactory.h"
#include "gt_modeproperty.h"
#include "gt_modetypeproperty.h"
#include "gt_stringproperty.h"
#include "gt_qtutilities.h"
#include <QtConcurrent/QtConcurrent>


#include "gt_object.h"

/**
 * A mode property with sub properties in each mode.
 *
 * The sub properties are members to keep them alive for the entire
 * lifetime of the property.
 */
class TestValueModeProperty : public GtModeProperty
{
public:
    TestValueModeProperty(const QString& id, const QString& name) :
        GtModeProperty(id, name, QStringLiteral("")),
        m_byNumber(QStringLiteral("by number"), QStringLiteral("by number")),
        m_byText(QStringLiteral("by text"), QStringLiteral("by text")),
        m_doubleValue(QStringLiteral("doubleValue"),
                      QStringLiteral("double value")),
        m_testName(QStringLiteral("testName"), QStringLiteral("test name"))
    {
        m_byNumber.registerSubProperty(m_doubleValue);
        m_byText.registerSubProperty(m_testName);
        registerSubProperty(m_byNumber);
        registerSubProperty(m_byText);
        m_testName.setOptional(true);
    }

private:
    GtModeTypeProperty m_byNumber;
    GtModeTypeProperty m_byText;
    GtDoubleProperty m_doubleValue;
    GtStringProperty m_testName;
};

/**
 * A test object whose properties include a property struct container
 * with a mode property member.
 */
class TestValueModeObject : public GtObject
{
    Q_OBJECT

public:
    // Q_INVOKABLE is required so that the meta object records the
    // constructor and the factory can instantiate the class via
    // QMetaObject::newInstance() during memento restore.
    Q_INVOKABLE explicit TestValueModeObject(GtObject* parent = nullptr) :
        GtObject(parent),
        m_structContainer(QStringLiteral("structContainer"),
                          QStringLiteral("Struct container"))
    {
        setObjectName(QStringLiteral("testValueModeObject"));

        GtPropertyStructDefinition paramSet(QStringLiteral("parms"));
        paramSet.defineMember(QStringLiteral("valueMode"),
                              gt::makePropertyFactory<TestValueModeProperty>());
        m_structContainer.registerAllowedType(paramSet);
        registerPropertyStructContainer(m_structContainer);
    }

    GtPropertyStructContainer m_structContainer;
};

/// This is a test fixture
class TestGtStructProperty : public ::testing::Test
{
};


TEST_F(TestGtStructProperty, buildPoint3d)
{
    GtPropertyStructDefinition point3dClz("point_3d");

    point3dClz.defineMember("x", gt::makeDoubleProperty(1.0));
    point3dClz.defineMember("y", gt::makeDoubleProperty(2.0));
    point3dClz.defineMember("z", gt::makeDoubleProperty(3.0));

    auto p1 = point3dClz.newInstance("p1");

    EXPECT_EQ("point_3d", p1->typeName().toStdString());
    EXPECT_EQ("p1", p1->ident().toStdString());


    EXPECT_TRUE(p1->findProperty("_this_does_not_exist_") == nullptr);

    auto props = p1->properties();
    EXPECT_EQ(3, props.size());
    EXPECT_EQ("x", props[0]->ident().toStdString());
    EXPECT_EQ("y", props[1]->ident().toStdString());
    EXPECT_EQ("z", props[2]->ident().toStdString());

    auto px = p1->findProperty("x");
    auto py = p1->findProperty("y");
    auto pz = p1->findProperty("z");

    ASSERT_TRUE(px != nullptr);
    ASSERT_TRUE(py != nullptr);
    ASSERT_TRUE(pz != nullptr);

    EXPECT_EQ("x", px->ident().toStdString());
    EXPECT_EQ("y", py->ident().toStdString());
    EXPECT_EQ("z", pz->ident().toStdString());

    // check values
    EXPECT_EQ(1.0, px->value<double>());
    EXPECT_EQ(2.0, py->value<double>());
    EXPECT_EQ(3.0, pz->value<double>());

    std::cout << px->metaObject()->className() << std::endl;
}

TEST_F(TestGtStructProperty, findDynamicSizeProperty)
{
    TestObject obj;

    ASSERT_TRUE(obj.findPropertyContainer("environmentVars") != nullptr);

    ASSERT_TRUE(obj.findPropertyContainer("_thisDoesNotExist_") == nullptr);
}

TEST_F(TestGtStructProperty, checkPropertySize)
{
    TestObject obj;

    EXPECT_EQ(0u, obj.environmentVars.size());

    auto* props = obj.findPropertyContainer("environmentVars");
    ASSERT_TRUE(props != nullptr);

    EXPECT_EQ(0u, props->size());

    obj.addEnvironmentVar("PATH", "/usr/bin");

    EXPECT_EQ(1u, props->size());
}

TEST_F(TestGtStructProperty, checkContent)
{
    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");

    auto* props = obj.findPropertyContainer("environmentVars");

    ASSERT_EQ(1u, props->size());

    auto& props0 = props->at(0);

    EXPECT_EQ(QString("PATH"), props0.getMemberVal<QString>("name"));
    EXPECT_EQ(QString("/usr/bin"), props0.getMemberVal<QString>("value"));

    bool okay = true;
    props0.getMemberVal<QString>("_not_existentent_", &okay);
    EXPECT_FALSE(okay);

    EXPECT_FALSE(props0.setMemberVal("_not_existentent_", "Welt"));
    EXPECT_TRUE(props0.setMemberVal("value", "/usr/local/bin"));

    okay = true;
    props0.getMemberVal<int>("value", &okay);
    EXPECT_FALSE(okay);
}

TEST_F(TestGtStructProperty, write)
{
    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");
    obj.addEnvironmentVar("LD_DEBUG", "1");

    auto memento = obj.toMemento(false);
    QDomDocument doc("");
    auto docElem = memento.documentElement();

    doc.appendChild(docElem);

    gt::xml::writeDomDocumentToFile("test.xml", doc);

    QDomElement container = docElem.firstChildElement("property-container");
    ASSERT_FALSE(container.isNull());

    EXPECT_EQ(QString("environmentVars").toStdString(),
              container.attribute("name").toStdString());

    // There are 2 variables defined
    auto prop1 = container.firstChildElement("property");
    ASSERT_FALSE(prop1.isNull());

    EXPECT_EQ(QString("EnvironmentVarsStruct"), prop1.attribute("type"));

    auto name1 = prop1.firstChildElement();
    EXPECT_EQ("property", name1.tagName());
    EXPECT_EQ("name", name1.attribute("name"));
    EXPECT_EQ("QString", name1.attribute("type"));

    EXPECT_EQ(QString("PATH").toStdString(),
              name1.text().toStdString());

    auto value1 = name1.nextSiblingElement();
    EXPECT_EQ("property", value1.tagName());
    EXPECT_EQ("value", value1.attribute("name"));
    EXPECT_EQ("QString", value1.attribute("type"));


    EXPECT_EQ(QString("/usr/bin").toStdString(),
              value1.text().toStdString());

    auto prop2 = prop1.nextSiblingElement("property");
    ASSERT_FALSE(prop2.isNull());


    auto name2 = prop2.firstChildElement();
    EXPECT_EQ("property", name2.tagName());
    EXPECT_EQ("name", name2.attribute("name"));
    EXPECT_EQ("QString", name2.attribute("type"));
    EXPECT_EQ("LD_DEBUG", name2.text());

    auto value2 = name2.nextSiblingElement();
    EXPECT_EQ("property", value2.tagName());
    EXPECT_EQ("value", value2.attribute("name"));
    EXPECT_EQ("QString", value2.attribute("type"));


    EXPECT_EQ(QString("1").toStdString(),
              value2.text().toStdString());

    auto prop3 = prop2.nextSiblingElement("property");
    ASSERT_TRUE(prop3.isNull());

}

TEST_F(TestGtStructProperty, readFromMemento)
{
    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");
    obj.addEnvironmentVar("LD_DEBUG", "1");

    auto memento = obj.toMemento(false);

    TestObject newObj;

    EXPECT_EQ(0u, newObj.environmentVars.size());

    memento.mergeTo(newObj, *gtObjectFactory);

    // check equality of both objects by comparing the mementos
    EXPECT_TRUE(GtObjectMementoDiff(memento, newObj.toMemento()).isNull());

    ASSERT_EQ(2u, newObj.environmentVars.size());

    const auto& entry0 = newObj.environmentVars[0];
    EXPECT_EQ(QString("PATH"), entry0.getMemberVal<QString>("name"));
    EXPECT_EQ(QString("/usr/bin"), entry0.getMemberVal<QString>("value"));

    const auto& entry1 = newObj.environmentVars[1];
    EXPECT_EQ(QString("LD_DEBUG"), entry1.getMemberVal<QString>("name"));
    EXPECT_EQ(QString("1"), entry1.getMemberVal<QString>("value"));

    std::cout << "Change an entry. Expting a signal triggered..." << std::endl;
    bool entryChanged = false;
    GtObject::connect(&newObj.environmentVars,
                      &GtPropertyStructContainer::entryChanged,
                      &newObj.environmentVars,
                      [&entryChanged](int /* idx */, GtAbstractProperty* p){
                          ASSERT_TRUE(p != nullptr);

                          entryChanged = true;
                          gtInfo() << "Signal entry changed. New value: " << p->valueToVariant();
                      });
    newObj.environmentVars[0].setMemberVal("name", "welt");
    EXPECT_EQ(true, entryChanged);
}

TEST_F(TestGtStructProperty, readMissingDynprop)
{
    TestObject obj;

    auto memento = obj.toMemento(false);
    // remove the dynamic property from the memento
    memento.propertyContainers.clear();

    TestObject newObj;
    newObj.addEnvironmentVar("PATH", "/usr/bin");
    newObj.addEnvironmentVar("LD_DEBUG", "1");

    EXPECT_EQ(2u, newObj.environmentVars.size());

    // hence, the memento should not delete / change the
    // environment vars, since it was deleted from the memento
    memento.mergeTo(newObj, *gtObjectFactory);

    EXPECT_EQ(2u, newObj.environmentVars.size());
}

TEST_F(TestGtStructProperty, readXmlToMemento)
{
    QString xmlstr = R"(<?xml version="1.0" encoding="UTF-8"?>
<object class="GtObject" name="testobject" uuid="{objuid}">
    <property-container name="environmentVars">
        <property name="{p1uid}" type="EnvironmentVarsStruct">
            <property name="name" type="QString">PATH</property>
            <property name="value" type="QString">/usr/bin</property>
        </property>
        <property name="{p2uid}" type="EnvironmentVarsStruct">
            <property name="name" type="QString">LD_DEBUG</property>
            <property name="value" type="QString">1</property>
        </property>
    </property-container>
</object>)";

    QDomDocument doc;
    ASSERT_TRUE(doc.setContent(xmlstr));

    GtObjectMemento m(doc.documentElement());

    EXPECT_EQ("{objuid}", m.uuid());
    EXPECT_EQ(0, m.childObjects.size());
    EXPECT_EQ(0, m.properties.size());

    ASSERT_EQ(1, m.propertyContainers.size());

    const auto& cont = m.propertyContainers[0];
    EXPECT_EQ("environmentVars", cont.name.toStdString());

    ASSERT_EQ(2, cont.childProperties.size());

    auto entry0 = cont.childProperties[0];
    EXPECT_EQ("{p1uid}", entry0.name);
    EXPECT_EQ("EnvironmentVarsStruct", entry0.dataType());

    ASSERT_EQ(2, entry0.childProperties.size());
    auto e0p0 = entry0.childProperties[0];
    EXPECT_EQ("name", e0p0.name.toStdString());
    EXPECT_EQ("QString", e0p0.dataType().toStdString());
    EXPECT_EQ("PATH", e0p0.data().toString().toStdString());

    auto e0p1 = entry0.childProperties[1];
    EXPECT_EQ("value", e0p1.name.toStdString());
    EXPECT_EQ("QString", e0p1.dataType().toStdString());
    EXPECT_EQ("/usr/bin", e0p1.data().toString().toStdString());

    auto entry1 = cont.childProperties[1];
    EXPECT_EQ("{p2uid}", entry1.name);
    EXPECT_EQ("EnvironmentVarsStruct", entry1.dataType());


    ASSERT_EQ(2, entry1.childProperties.size());
    auto e1p0 = entry1.childProperties[0];
    EXPECT_EQ("name", e1p0.name.toStdString());
    EXPECT_EQ("QString", e1p0.dataType().toStdString());
    EXPECT_EQ("LD_DEBUG", e1p0.data().toString().toStdString());

    auto e1p1 = entry1.childProperties[1];
    EXPECT_EQ("value", e1p1.name.toStdString());
    EXPECT_EQ("QString", e1p1.dataType().toStdString());
    EXPECT_EQ("1", e1p1.data().toString().toStdString());
}

TEST_F(TestGtStructProperty, mementoDiffPlausibility)
{
    TestObject obj;
    auto beforeMemento = obj.toMemento();
    auto afterMemento = obj.toMemento();

    EXPECT_TRUE(GtObjectMementoDiff(beforeMemento, afterMemento).isNull());

    obj.addEnvironmentVar("PATH", "/usr/bin");

    afterMemento = obj.toMemento();
    EXPECT_FALSE(GtObjectMementoDiff(beforeMemento, afterMemento).isNull());

}

TEST_F(TestGtStructProperty, mementoDiffElementChanged)
{    
    TestObject obj;

    // add entry
    obj.addEnvironmentVar("PATH", "/usr/bin");

    auto beforeMemento = obj.toMemento();

    // change entry
    obj.environmentVars.at(0).setMemberVal("value", "/usr/local/bin");

    auto afterMemento = obj.toMemento();

    GtObjectMementoDiff diff(beforeMemento, afterMemento);


    /* The diff should like like the following
    <object name="" uuid="{608b7f9a-d81c-453c-ac99-efc621b753b5}" class="GtObject">
     <diff-property-container-entry-change name="environmentVars" entryName="{977e7d6f-0a20-4f6c-a027-7bf7ac70cb12}">
      <diff-property-change name="value" type="QString">
       <oldVal>/usr/bin</oldVal>
       <newVal>/usr/local/bin</newVal>
      </diff-property-change>
     </diff-property-container-entry-change>
    </object>
    */

    ASSERT_FALSE(diff.isNull());

    // check diff content
    auto objectElem = diff.documentElement();
    EXPECT_TRUE(objectElem.attribute("uuid") == obj.uuid());

    auto diffElem = objectElem.firstChildElement();
    ASSERT_TRUE(diffElem.tagName() == "diff-property-container-entry-change");
    EXPECT_TRUE(diffElem.attribute("name") == "environmentVars");
    EXPECT_TRUE(diffElem.attribute("entryName") == obj.environmentVars.at(0).ident());

    // only one prop has changed
    ASSERT_EQ(1, diffElem.childNodes().size());

    auto propChangedElem = diffElem.firstChildElement();
    ASSERT_TRUE(propChangedElem.tagName() == "diff-property-change");
    ASSERT_TRUE(propChangedElem.attribute("name") == "value");
    ASSERT_TRUE(propChangedElem.attribute("type") == "QString");

    ASSERT_EQ(2, propChangedElem.childNodes().size());

    auto oldVal = propChangedElem.firstChildElement("oldVal");
    ASSERT_FALSE(oldVal.isNull());
    EXPECT_TRUE(oldVal.text() == "/usr/bin");

    auto newVal = propChangedElem.firstChildElement("newVal");
    ASSERT_FALSE(newVal.isNull());
    EXPECT_TRUE(newVal.text() == "/usr/local/bin");
}

TEST_F(TestGtStructProperty, mementoDiffElementAdded)
{
    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");
    auto beforeMemento = obj.toMemento();

    obj.addEnvironmentVar("LD_LIBRARY_PATH", "/usr/lib");
    auto afterMemento = obj.toMemento();

    GtObjectMementoDiff diff(beforeMemento, afterMemento);

    ASSERT_FALSE(diff.isNull());

    // check diff content
    auto objectElem = diff.documentElement();
    EXPECT_TRUE(objectElem.attribute("uuid") == obj.uuid());

    auto diffElem = objectElem.firstChildElement();
    ASSERT_TRUE(diffElem.tagName() == "diff-property-container-entry-add");
    EXPECT_TRUE(diffElem.attribute("name") == "environmentVars");
    EXPECT_TRUE(diffElem.attribute("index") == "1");

    // next is the new entry
    EXPECT_EQ(1, diffElem.childNodes().size());
    auto newEntry = diffElem.firstChildElement();

    EXPECT_TRUE(newEntry.tagName() == "property");
    EXPECT_TRUE(newEntry.attribute("name") == obj.environmentVars.at(1).ident());
    EXPECT_TRUE(newEntry.attribute("type") == "EnvironmentVarsStruct");

    // it should have two sub properties
    ASSERT_EQ(2, newEntry.childNodes().size());

    auto propName = newEntry.firstChildElement();
    EXPECT_TRUE(propName.tagName() == "property");
    EXPECT_TRUE(propName.attribute("name") == "name");
    EXPECT_TRUE(propName.attribute("type") == "QString");
    EXPECT_TRUE(propName.text() == "LD_LIBRARY_PATH");

    auto propValue = propName.nextSiblingElement();
    EXPECT_TRUE(propValue.tagName() == "property");
    EXPECT_TRUE(propValue.attribute("name") == "value");
    EXPECT_TRUE(propValue.attribute("type") == "QString");
    EXPECT_TRUE(propValue.text() == "/usr/lib");
}

TEST_F(TestGtStructProperty, mementoDiffElementRemoved)
{
    // instead of removing an element, we simply switch before/after
    // as removing is not yet implemented

    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");
    auto beforeMemento = obj.toMemento();

    obj.addEnvironmentVar("LD_LIBRARY_PATH", "/usr/lib");
    auto afterMemento = obj.toMemento();

    // Yes, this is intentional
    GtObjectMementoDiff diff(afterMemento, beforeMemento);

    ASSERT_FALSE(diff.isNull());

    // check diff content
    auto objectElem = diff.documentElement();
    EXPECT_TRUE(objectElem.attribute("uuid") == obj.uuid());

    auto diffElem = objectElem.firstChildElement();
    ASSERT_TRUE(diffElem.tagName() == "diff-property-container-entry-remove");
    EXPECT_TRUE(diffElem.attribute("name") == "environmentVars");
    EXPECT_TRUE(diffElem.attribute("index") == "1");

    // next is the new entry
    EXPECT_EQ(1, diffElem.childNodes().size());
    auto newEntry = diffElem.firstChildElement();

    EXPECT_TRUE(newEntry.tagName() == "property");
    EXPECT_TRUE(newEntry.attribute("name") == obj.environmentVars.at(1).ident());
    EXPECT_TRUE(newEntry.attribute("type") == "EnvironmentVarsStruct");

    // it should have two sub properties
    ASSERT_EQ(2, newEntry.childNodes().size());

    auto propName = newEntry.firstChildElement();
    EXPECT_TRUE(propName.tagName() == "property");
    EXPECT_TRUE(propName.attribute("name") == "name");
    EXPECT_TRUE(propName.attribute("type") == "QString");
    EXPECT_TRUE(propName.text() == "LD_LIBRARY_PATH");

    auto propValue = propName.nextSiblingElement();
    EXPECT_TRUE(propValue.tagName() == "property");
    EXPECT_TRUE(propValue.attribute("name") == "value");
    EXPECT_TRUE(propValue.attribute("type") == "QString");
    EXPECT_TRUE(propValue.text() == "/usr/lib");
}

TEST_F(TestGtStructProperty, applyDiffElementChanged)
{
    TestObject obj;

    // add entry
    obj.addEnvironmentVar("PATH", "/usr/bin");

    auto beforeMemento = obj.toMemento();

    TestObject obj2;
    // create a clone
    beforeMemento.mergeTo(obj2, *gtObjectFactory);

    ASSERT_EQ(obj.uuid(), obj2.uuid());
    ASSERT_EQ(1, obj2.environmentVars.size());

    // change entry
    auto& obj2Entry = obj2.environmentVars.at(0);
    obj2Entry.setMemberVal("value", "/usr/local/bin");
    obj2Entry.setMemberVal("name", "LD_LIBRARY_PATH");

    auto afterMemento = obj2.toMemento();

    GtObjectMementoDiff diff(beforeMemento, afterMemento);

    EXPECT_TRUE(obj.applyDiff(diff));

    auto& objEntry = obj.environmentVars.at(0);
    EXPECT_EQ("/usr/local/bin",
        objEntry.getMemberVal<QString>("value").toStdString());
    EXPECT_EQ("LD_LIBRARY_PATH",
              objEntry.getMemberVal<QString>("name").toStdString());


    // revert diff to obj2, it should result in the original obj data
    EXPECT_TRUE(obj2.revertDiff(diff));

    EXPECT_EQ("/usr/bin",
              obj2Entry.getMemberVal<QString>("value").toStdString());
    EXPECT_EQ("PATH",
              obj2Entry.getMemberVal<QString>("name").toStdString());
}

TEST_F(TestGtStructProperty, applyDiffElementAdded)
{
    TestObject obj;

    // add entry
    obj.addEnvironmentVar("PATH", "/usr/bin");

    auto beforeMemento = obj.toMemento();

    TestObject obj2;
    // create a clone
    beforeMemento.mergeTo(obj2, *gtObjectFactory);
    obj2.addEnvironmentVar("LD_LIBRARY_PATH", "/usr/lib");
    ASSERT_EQ(2, obj2.environmentVars.size());

    auto afterMemento = obj2.toMemento();

    GtObjectMementoDiff diff(beforeMemento, afterMemento);
    ASSERT_FALSE(diff.isNull());

    // Apply diff to first obj, it should recreate the second item
    EXPECT_TRUE(obj.applyDiff(diff));

    ASSERT_EQ(2, obj.environmentVars.size());

    EXPECT_EQ("PATH", obj.environmentVars[0]
                          .getMemberVal<QString>("name").toStdString());
    EXPECT_EQ("/usr/bin", obj.environmentVars[0]
                              .getMemberVal<QString>("value").toStdString());
    EXPECT_EQ("LD_LIBRARY_PATH", obj.environmentVars[1]
                                     .getMemberVal<QString>("name").toStdString());
    EXPECT_EQ("/usr/lib", obj.environmentVars[1]
                              .getMemberVal<QString>("value").toStdString());

    // make sure the uuids match, since apply must recover these
    EXPECT_EQ(obj.environmentVars[1].ident(), obj2.environmentVars[1].ident());

    // applying again should fail, size must be still 2
    EXPECT_FALSE(obj.applyDiff(diff));
    EXPECT_EQ(2, obj.environmentVars.size());

    // revert diff, object must only include the first entry (path, /usr/bin)
    EXPECT_TRUE(obj.revertDiff(diff));
    EXPECT_EQ(1, obj.environmentVars.size());

    EXPECT_EQ("PATH",
              obj.environmentVars[0].getMemberVal<QString>("name").toStdString());
    EXPECT_EQ("/usr/bin",
              obj.environmentVars[0].getMemberVal<QString>("value").toStdString());

    EXPECT_FALSE(obj.revertDiff(diff));
    ASSERT_EQ(1, obj.environmentVars.size());

    obj.environmentVars.clear();
    EXPECT_FALSE(obj.applyDiff(diff));
    ASSERT_EQ(0, obj.environmentVars.size());
}

TEST_F(TestGtStructProperty, applyDiffElementRemoved)
{
    TestObject obj;

    // add entry
    obj.addEnvironmentVar("PATH", "/usr/bin");
    obj.addEnvironmentVar("LD_LIBRARY_PATH", "/usr/lib");

    auto beforeUuid = obj.environmentVars[1].ident();

    auto beforeMemento = obj.toMemento();
    auto afterMemento = beforeMemento;
    afterMemento.propertyContainers[0].childProperties.remove(1);

    GtObjectMementoDiff diff(beforeMemento, afterMemento);
    ASSERT_FALSE(diff.isNull());

    EXPECT_TRUE(obj.applyDiff(diff));

    ASSERT_EQ(1, obj.environmentVars.size());

    EXPECT_EQ("PATH", obj.environmentVars[0]
                          .getMemberVal<QString>("name").toStdString());
    EXPECT_EQ("/usr/bin", obj.environmentVars[0]
                              .getMemberVal<QString>("value").toStdString());


    // applying again should fail, size must be still 2
    EXPECT_FALSE(obj.applyDiff(diff));
    EXPECT_EQ(1, obj.environmentVars.size());

    // revert diff, object must only include the first entry (path, /usr/bin)
    EXPECT_TRUE(obj.revertDiff(diff));
    ASSERT_EQ(2, obj.environmentVars.size());

    const auto &var0 = obj.environmentVars[0];
    const auto &var1 = obj.environmentVars[1];

    EXPECT_EQ("PATH",
              var0.getMemberVal<QString>("name").toStdString());
    EXPECT_EQ("/usr/bin",
              var0.getMemberVal<QString>("value").toStdString());
    EXPECT_EQ("LD_LIBRARY_PATH",
              var1.getMemberVal<QString>("name").toStdString());
    EXPECT_EQ("/usr/lib",
              var1.getMemberVal<QString>("value").toStdString());

    // make sure the uuids match, since apply must recover these
    EXPECT_EQ(beforeUuid, obj.environmentVars[1].ident());

    EXPECT_FALSE(obj.revertDiff(diff));
    ASSERT_EQ(2, obj.environmentVars.size());
}

TEST_F(TestGtStructProperty, verifySignals)
{
    TestObject obj;

    /// records changed index an change name
    struct Change
    {
        int idx;
        QString ident;
    };

    /// records removed index (before and after removal)
    struct Removal
    {
        int beforeIdx = -1;   // index reported by entryAboutToBeRemoved
        int beforeSize = -1;  // number of entries during entryAboutToBeRemoved
        int removedIdx = -1;  // index reported by entryRemoved
        int removedSize = -1; // number of entries during entryRemoved
        QString name; // name of the entry, read in entryAboutToBeRemoved
        bool subPropsAccessible =
            false;                // sub properties of the entry are reachable
        bool isEntryGone = false; // entry is not part of the container anymore
    };

    QVector<int> added;
    QVector<Removal> removals;
    QVector<Change> changed;

    // ident of the entry that is currently being removed
    QString currentIdent;

    QObject::connect(&obj.environmentVars,
                     &GtPropertyStructContainer::entryChanged, &obj,
                     [&](int idx, GtAbstractProperty* p) {
                         assert(p);
                         changed.push_back({idx, p->ident()});
                     });
    QObject::connect(&obj.environmentVars,
                     &GtPropertyStructContainer::entryAdded, &obj,
                     [&](int idx) { added.push_back(idx); });
    QObject::connect(
        &obj.environmentVars, &GtPropertyStructContainer::entryAboutToBeRemoved,
        &obj, [&](int idx) {
            // the entry and its properties are still accessible
            const auto& entry = obj.environmentVars.at(idx);

            Removal r;
            r.beforeIdx = idx;
            r.beforeSize = static_cast<int>(obj.environmentVars.size());
            r.name = entry.getMemberVal<QString>("name");
            r.subPropsAccessible = entry.findProperty("name") != nullptr &&
                                   entry.findProperty("value") != nullptr;

            currentIdent = entry.ident();
            removals.push_back(r);
        });
    QObject::connect(
        &obj.environmentVars, &GtPropertyStructContainer::entryRemoved, &obj,
        [&](int idx) {
            ASSERT_FALSE(removals.isEmpty());

            Removal& r = removals.back();
            r.removedIdx = idx;
            r.removedSize = static_cast<int>(obj.environmentVars.size());
            r.isEntryGone = obj.environmentVars.findEntry(currentIdent) ==
                            obj.environmentVars.end();
        });

    // add one entry
    obj.addEnvironmentVar("PATH", "/usr/bin");

    ASSERT_EQ(obj.environmentVars.size(), 1);
    ASSERT_EQ(added.size(), 1);
    ASSERT_EQ(removals.size(), 0);
    ASSERT_EQ(changed.size(), 2);

    EXPECT_EQ(added[0], 0);
    EXPECT_EQ(changed[0].idx, 0);
    EXPECT_EQ(changed[0].ident.toStdString(), "name");
    EXPECT_EQ(changed[1].idx, 0);
    EXPECT_EQ(changed[1].ident.toStdString(), "value");

    changed.clear();
    added.clear();

    // add next entry
    obj.addEnvironmentVar("LD_LIBRARY_PATH", "/usr/lib");

    ASSERT_EQ(obj.environmentVars.size(), 2);
    ASSERT_EQ(added.size(), 1);
    ASSERT_EQ(removals.size(), 0);
    ASSERT_EQ(changed.size(), 2);

    EXPECT_EQ(added[0], 1);
    EXPECT_EQ(changed[0].idx, 1);
    EXPECT_EQ(changed[0].ident.toStdString(), "name");
    EXPECT_EQ(changed[1].idx, 1);
    EXPECT_EQ(changed[1].ident.toStdString(), "value");

    changed.clear();
    added.clear();

    // change entry
    ASSERT_TRUE(obj.environmentVars[1].setMemberVal("name", "PREFIX"));

    ASSERT_EQ(obj.environmentVars.size(), 2);
    ASSERT_EQ(added.size(), 0);
    ASSERT_EQ(removals.size(), 0);
    ASSERT_EQ(changed.size(), 1);

    EXPECT_EQ(changed[0].idx, 1);
    EXPECT_EQ(changed[0].ident.toStdString(), "name");

    changed.clear();
    added.clear();

    // remove entry
    obj.environmentVars.removeEntry(obj.environmentVars.begin());

    ASSERT_EQ(added.size(), 0);
    ASSERT_EQ(changed.size(), 0);
    ASSERT_EQ(removals.size(), 1);

    // the entry and its properties were still accessible,
    // when 'entryAboutToBeRemoved' was emitted
    EXPECT_EQ(removals[0].beforeIdx, 0);
    EXPECT_EQ(removals[0].beforeSize, 2);
    EXPECT_EQ(removals[0].name.toStdString(), "PATH");
    EXPECT_TRUE(removals[0].subPropsAccessible);

    // the entry was gone, when 'entryRemoved' was emitted
    EXPECT_EQ(removals[0].removedIdx, 0);
    EXPECT_EQ(removals[0].removedSize, 1);
    EXPECT_TRUE(removals[0].isEntryGone);

    EXPECT_EQ(obj.environmentVars.size(), 1);

    removals.clear();

    // remove last entry
    obj.environmentVars.removeEntry(obj.environmentVars.begin());

    ASSERT_EQ(added.size(), 0);
    ASSERT_EQ(changed.size(), 0);
    ASSERT_EQ(removals.size(), 1);

    EXPECT_EQ(removals[0].beforeIdx, 0);
    EXPECT_EQ(removals[0].beforeSize, 1);
    EXPECT_EQ(removals[0].name.toStdString(), "PREFIX");
    EXPECT_TRUE(removals[0].subPropsAccessible);

    EXPECT_EQ(removals[0].removedIdx, 0);
    EXPECT_EQ(removals[0].removedSize, 0);
    EXPECT_TRUE(removals[0].isEntryGone);

    EXPECT_EQ(obj.environmentVars.size(), 0);
}

/// Removing all entries at once emits a pair of "about to be removed" and
/// "removed" signals for every entry, following the order of the entries.
TEST_F(TestGtStructProperty, clearSignals)
{
    TestObject obj;

    obj.addEnvironmentVar("PATH", "/usr/bin");
    obj.addEnvironmentVar("LD_LIBRARY_PATH", "/usr/lib");
    obj.addEnvironmentVar("PREFIX", "/opt");

    // records the signals in the order they have been received
    QStringList log;

    QObject::connect(
        &obj.environmentVars, &GtPropertyStructContainer::entryAboutToBeRemoved,
        &obj, [&](int idx) {
            log << QString("about to remove %1 '%2'")
                       .arg(idx)
                       .arg(obj.environmentVars.at(idx).getMemberVal<QString>(
                           "name"));
        });
    QObject::connect(&obj.environmentVars,
                     &GtPropertyStructContainer::entryRemoved, &obj,
                     [&](int idx) { log << QString("removed %1").arg(idx); });

    obj.environmentVars.clear();

    // verify order of logged signals
    EXPECT_EQ(log.join(", ").toStdString(),
              "about to remove 0 'PATH', removed 0, "
              "about to remove 0 'LD_LIBRARY_PATH', removed 0, "
              "about to remove 0 'PREFIX', removed 0");

    EXPECT_EQ(obj.environmentVars.size(), 0);
}

/**
 * @brief This tests checks the functionality of property
 * container inside dummy objects
 */
TEST_F(TestGtStructProperty, propContainerDummyObj)
{
    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");
    auto memento = obj.toMemento();

    ASSERT_EQ(1, memento.propertyContainers.size());

    auto objnew = memento.toObject(*gtObjectFactory);

    ASSERT_TRUE(objnew != nullptr);
    ASSERT_TRUE(objnew->isDummy());

    auto mementoNew = objnew->toMemento();
    EXPECT_EQ(1, mementoNew.propertyContainers.size());

    auto envVarsMemento = mementoNew.propertyContainers.at(0);
    ASSERT_EQ(1, envVarsMemento.childProperties.size());

    auto entry = envVarsMemento.childProperties.at(0);
    ASSERT_EQ(2, entry.childProperties.size());

    EXPECT_EQ("PATH", entry.childProperties[0].data().toString().toStdString());
    EXPECT_EQ("/usr/bin", entry.childProperties[1].data().toString().toStdString());
}

/*
 * This test checks, that a signal change from a property struct entry
 * is really propagated to the parent object
 *
 * This was initially not the case, as the thread switching was not properly
 * propagated to all childs
 */
TEST_F(TestGtStructProperty, moveToThreadBug)
{
    auto mainThread = QThread::currentThread();

    std::unique_ptr<TestObject> obj;
    QtConcurrent::run([&obj, &mainThread](){
        obj.reset(new TestObject);
        obj->addEnvironmentVar("hallo", "welt");
        gt::moveToThread(*obj, mainThread);
    }).waitForFinished();

    using dataChangedT = void (TestObject::*)(GtObject*, GtAbstractProperty*);
    bool changed = false;
    QObject::connect(
        obj.get(),
        static_cast<dataChangedT>(&TestObject::dataChanged),
        obj.get(),
        [&changed](GtObject*, GtAbstractProperty*)
    {
        changed = true;
    });

    ASSERT_TRUE(obj != nullptr);
    ASSERT_EQ(obj->environmentVars.size(), 1u);
    EXPECT_FALSE(changed);

    obj->environmentVars.at(0).setMemberVal("value", "world");
    EXPECT_TRUE(changed);
}

TEST_F(TestGtStructProperty, checkPropagateElementAdded)
{
    TestObject obj;

    using dataChangedT = void (TestObject::*)(GtObject*);

    bool changed=false;

    QObject::connect(
        &obj,
        static_cast<dataChangedT>(&TestObject::dataChanged),
        &obj,
        [&changed](GtObject*)
        {
            changed = true;
        });

    obj.addEnvironmentVar("test", "value");

    EXPECT_EQ(changed, true);
}

TEST_F(TestGtStructProperty, checkPropagateElementRemoved)
{
    TestObject obj;
    obj.addEnvironmentVar("test", "value");

    using dataChangedT = void (TestObject::*)(GtObject*);

    bool changed=false;

    QObject::connect(
        &obj,
        static_cast<dataChangedT>(&TestObject::dataChanged),
        &obj,
        [&changed](GtObject*)
        {
            changed = true;
        });

    auto* vars = obj.findPropertyContainer("environmentVars");
    ASSERT_TRUE(vars);

    vars->removeEntry(vars->begin());

    EXPECT_EQ(changed, true);
}

/**
 * Regression test: values of properties nested below a struct entry's
 * members (e.g. inside a GtModeProperty branch) used to be written to the
 * memento/XML, but were not restored, because the memento import of struct
 * entries only handled the top-level members. After a round trip, all nested
 * sub-property values must be restored again.
 */
TEST_F(TestGtStructProperty, restoreMementoOfNestedContainers)
{
    if (!gtObjectFactory->knownClass(QStringLiteral("TestValueModeObject")))
    {
        gtObjectFactory->registerClass(TestValueModeObject::staticMetaObject,
                                       QStringLiteral("UnitTest"));
    }

    TestValueModeObject object;
    object.setFactory(gtObjectFactory);

    // Entry using the mode "by text": the nested string value lives two
    // levels below the struct entry (entry -> valueMode -> by text).
    auto& entryByText = object.m_structContainer.newEntry(
        QStringLiteral("parms"), QStringLiteral("entryByText"));
    ASSERT_TRUE(entryByText.setMemberVal(QStringLiteral("valueMode"),
                                         QStringLiteral("by text")));
    auto* testName = qobject_cast<GtStringProperty*>(
        entryByText.findProperty(QStringLiteral("testName")));
    ASSERT_NE(testName, nullptr);
    testName->setVal(QStringLiteral("restored text"));
    // The non-selected mode branch of the same entry must retain its
    // value, too.
    ASSERT_TRUE(entryByText.setMemberVal(QStringLiteral("doubleValue"), 4.5));

    // Entry using the mode "by number": the nested double value lives in
    // the other branch of the mode property.
    auto& entryByNumber = object.m_structContainer.newEntry(
        QStringLiteral("parms"), QStringLiteral("entryByNumber"));
    ASSERT_TRUE(entryByNumber.setMemberVal(QStringLiteral("valueMode"),
                                           QStringLiteral("by number")));
    auto* doubleValue = qobject_cast<GtDoubleProperty*>(
        entryByNumber.findProperty(QStringLiteral("doubleValue")));
    ASSERT_NE(doubleValue, nullptr);
    doubleValue->setVal(3.25);
    // The non-selected mode branch of the same entry must retain its
    // value, too.
    ASSERT_TRUE(entryByNumber.setMemberVal(QStringLiteral("testName"),
                                           QStringLiteral("other text")));
    // Activate the optional member so that the round trip must restore
    // the active flag, too.
    auto* activeTestName = qobject_cast<GtStringProperty*>(
        entryByNumber.findProperty(QStringLiteral("testName")));
    ASSERT_NE(activeTestName, nullptr);
    activeTestName->setActive(true);

    // Round trip through the XML representation, like a file save/load.
    const QByteArray xml = object.toMemento().toByteArray();
    // The write side must actually persist the nested values, otherwise
    // the round trip below would pass vacuously.
    EXPECT_TRUE(xml.contains("restored text"));
    EXPECT_TRUE(xml.contains("3.25"));

    const auto restored =
        GtObjectMemento(xml).restore_unique<TestValueModeObject>(
            gtObjectFactory);
    ASSERT_NE(restored, nullptr);

    ASSERT_EQ(restored->m_structContainer.size(), 2);

    auto iterByText =
        restored->m_structContainer.findEntry(QStringLiteral("entryByText"));
    ASSERT_NE(iterByText, restored->m_structContainer.end());
    EXPECT_EQ(iterByText->getMemberVal<QString>(QStringLiteral("valueMode")),
              QStringLiteral("by text"));
    auto* restoredTestName = qobject_cast<GtStringProperty*>(
        iterByText->findProperty(QStringLiteral("testName")));
    ASSERT_NE(restoredTestName, nullptr);
    EXPECT_EQ(restoredTestName->getVal(), QStringLiteral("restored text"));
    // The double value of the non-selected "by number" branch of the
    // same entry was restored, too.
    auto* restoredByNumberDouble = qobject_cast<GtDoubleProperty*>(
        iterByText->findProperty(QStringLiteral("doubleValue")));
    ASSERT_NE(restoredByNumberDouble, nullptr);
    EXPECT_DOUBLE_EQ(restoredByNumberDouble->getVal(), 4.5);
    // The member is optional and was never activated, so it must stay
    // inactive after the round trip.
    EXPECT_FALSE(restoredTestName->isActive());

    auto iterByNumber =
        restored->m_structContainer.findEntry(QStringLiteral("entryByNumber"));
    ASSERT_NE(iterByNumber, restored->m_structContainer.end());
    EXPECT_EQ(iterByNumber->getMemberVal<QString>(QStringLiteral("valueMode")),
              QStringLiteral("by number"));
    auto* restoredDoubleValue = qobject_cast<GtDoubleProperty*>(
        iterByNumber->findProperty(QStringLiteral("doubleValue")));
    ASSERT_NE(restoredDoubleValue, nullptr);
    EXPECT_DOUBLE_EQ(restoredDoubleValue->getVal(), 3.25);
    // The string value of the non-selected "by text" branch of the same
    // entry was restored, too.
    auto* restoredByTextTestName = qobject_cast<GtStringProperty*>(
        iterByNumber->findProperty(QStringLiteral("testName")));
    ASSERT_NE(restoredByTextTestName, nullptr);
    EXPECT_EQ(restoredByTextTestName->getVal(), QStringLiteral("other text"));
    // The optional member was activated in the source entry, so it must
    // be active after the round trip, too.
    EXPECT_TRUE(restoredByTextTestName->isActive());

    // Merging into an object that already holds an entry with stale values
    // exercises the in-place update branch of the same restore path.
    TestValueModeObject target;
    target.setFactory(gtObjectFactory);
    auto& staleEntry = target.m_structContainer.newEntry(
        QStringLiteral("parms"), QStringLiteral("entryByText"));
    ASSERT_TRUE(staleEntry.setMemberVal(QStringLiteral("valueMode"),
                                        QStringLiteral("by text")));
    auto* staleTestName = qobject_cast<GtStringProperty*>(
        staleEntry.findProperty(QStringLiteral("testName")));
    ASSERT_NE(staleTestName, nullptr);
    staleTestName->setVal(QStringLiteral("stale value"));
    // Activate the stale member: the inactive flag of the source entry
    // must override it during the merge.
    staleTestName->setActive(true);

    ASSERT_TRUE(GtObjectMemento(xml).mergeTo(target, *gtObjectFactory));

    ASSERT_EQ(target.m_structContainer.size(), 2);
    auto iterStale =
        target.m_structContainer.findEntry(QStringLiteral("entryByText"));
    ASSERT_NE(iterStale, target.m_structContainer.end());
    auto* updatedTestName = qobject_cast<GtStringProperty*>(
        iterStale->findProperty(QStringLiteral("testName")));
    ASSERT_NE(updatedTestName, nullptr);
    EXPECT_EQ(updatedTestName->getVal(), QStringLiteral("restored text"));
    // The inactive flag of the source entry overrode the activated
    // stale member of the target.
    EXPECT_FALSE(updatedTestName->isActive());
    auto* targetDoubleValue = qobject_cast<GtDoubleProperty*>(
        target.m_structContainer.findEntry(QStringLiteral("entryByNumber"))
            ->findProperty(QStringLiteral("doubleValue")));
    ASSERT_NE(targetDoubleValue, nullptr);
    EXPECT_DOUBLE_EQ(targetDoubleValue->getVal(), 3.25);
}

namespace
{

using PropertyData = GtObjectMemento::PropertyData;

/**
 * Recursively finds a property node in a memento's property tree by its
 * name.
 */
PropertyData*
findPropertyDataByName(PropertyData* node, const QString& name)
{
    if (node == nullptr)
    {
        return nullptr;
    }

    if (node->name == name)
    {
        return node;
    }

    for (auto& child : node->childProperties)
    {
        if (auto* found = findPropertyDataByName(&child, name))
        {
            return found;
        }
    }

    return nullptr;
}

} // namespace

/**
 * A value that cannot be converted to the property's type must be skipped
 * without aborting the restore of the remaining properties. The already
 * existing value of the property is left unchanged, and the valid values
 * that follow are still restored.
 */
TEST_F(TestGtStructProperty, restoreMementoSkipsInvalidValue)
{
    if (!gtObjectFactory->knownClass(QStringLiteral("TestValueModeObject")))
    {
        gtObjectFactory->registerClass(TestValueModeObject::staticMetaObject,
                                       QStringLiteral("UnitTest"));
    }

    TestValueModeObject object;
    object.setFactory(gtObjectFactory);

    auto& entryByNumber = object.m_structContainer.newEntry(
        QStringLiteral("parms"), QStringLiteral("entryByNumber"));
    ASSERT_TRUE(entryByNumber.setMemberVal(QStringLiteral("valueMode"),
                                           QStringLiteral("by number")));
    auto* doubleValue = qobject_cast<GtDoubleProperty*>(
        entryByNumber.findProperty(QStringLiteral("doubleValue")));
    ASSERT_NE(doubleValue, nullptr);
    doubleValue->setVal(3.25);
    // A valid value in the SAME entry, serialized after the double value:
    // it must be restored even though the double value fails.
    ASSERT_TRUE(entryByNumber.setMemberVal(QStringLiteral("testName"),
                                           QStringLiteral("restored text")));

    // Corrupt the memento directly: the double value node of the
    // "entryByNumber" entry gets a string it cannot be converted to.
    GtObjectMemento memento = object.toMemento();
    ASSERT_EQ(memento.propertyContainers.size(), 1);
    PropertyData* entryByNumberNode = findPropertyDataByName(
        &memento.propertyContainers[0], QStringLiteral("entryByNumber"));
    ASSERT_NE(entryByNumberNode, nullptr);
    PropertyData* doubleValueNode = findPropertyDataByName(
        entryByNumberNode, QStringLiteral("doubleValue"));
    ASSERT_NE(doubleValueNode, nullptr);
    doubleValueNode->setData(QStringLiteral("not a double"));

    // The target already holds an entry with a valid, but stale, double
    // value. After the merge it must still hold that value, because the
    // corrupted value must be skipped without aborting the whole restore.
    TestValueModeObject target;
    target.setFactory(gtObjectFactory);
    auto& targetEntryByNumber = target.m_structContainer.newEntry(
        QStringLiteral("parms"), QStringLiteral("entryByNumber"));
    ASSERT_TRUE(targetEntryByNumber.setMemberVal(QStringLiteral("valueMode"),
                                                 QStringLiteral("by number")));
    auto* targetDoubleValue = qobject_cast<GtDoubleProperty*>(
        targetEntryByNumber.findProperty(QStringLiteral("doubleValue")));
    ASSERT_NE(targetDoubleValue, nullptr);
    targetDoubleValue->setVal(777.0);
    auto* targetTestName = qobject_cast<GtStringProperty*>(
        targetEntryByNumber.findProperty(QStringLiteral("testName")));
    ASSERT_NE(targetTestName, nullptr);
    targetTestName->setVal(QStringLiteral("stale text"));

    ASSERT_TRUE(memento.mergeTo(target, *gtObjectFactory));

    ASSERT_EQ(target.m_structContainer.size(), 1);

    // The corrupted value was skipped...
    auto* unchangedDoubleValue = qobject_cast<GtDoubleProperty*>(
        target.m_structContainer.findEntry(QStringLiteral("entryByNumber"))
            ->findProperty(QStringLiteral("doubleValue")));
    ASSERT_NE(unchangedDoubleValue, nullptr);
    EXPECT_DOUBLE_EQ(unchangedDoubleValue->getVal(), 777.0);

    // ...while the remaining (valid) properties of the SAME entry were
    // still restored: testName is serialized after doubleValue, so a
    // fail-fast restore would have skipped it.
    auto* updatedTestName = qobject_cast<GtStringProperty*>(
        target.m_structContainer.findEntry(QStringLiteral("entryByNumber"))
            ->findProperty(QStringLiteral("testName")));
    ASSERT_NE(updatedTestName, nullptr);
    EXPECT_EQ(updatedTestName->getVal(), QStringLiteral("restored text"));
}

#include "test_gt_structproperty.moc"
