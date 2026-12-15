/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: test_gt_objectmementodiff
 *
 *  Created on: 15.03.2016
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include "gtest/gtest.h"

#include "gt_objectmementodiff.h"
#include "gt_objectmemento.h"
#include "gt_object.h"
#include "test_gt_object.h"
#include "gt_objectfactory.h"
#include "gt_externalizationmanager.h"
#include "test_externalizedobject.h"
#include "test_propertycontainerobject.h"

#include <QDataStream>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>


namespace
{

/// Custom metatype without a QDataStream operator: the memento storage
/// falls back to generic type-only bytes for values of this type.
struct NonStreamableStruct
{
    int i{0};
    double d{0.0};
};

static_assert(sizeof(double) == sizeof(std::uint64_t),
              "double bit helpers require 64 bit doubles");

std::uint64_t
doubleBits(double value)
{
    std::uint64_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

double
doubleFromBits(std::uint64_t bits)
{
    double value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

/// quiet NaN with an explicit payload
double
makeNan(std::uint64_t payload)
{
    return doubleFromBits(0x7ff8000000000000ull |
                          (payload & 0x0007ffffffffffffull));
}

/// Counts all diff elements with the given tag name, optionally
/// restricted to a specific "name" attribute. Returns 0 for a null diff.
int
countDiffElements(const GtObjectMementoDiff& diff, const char* tagName,
                  const char* nameAttr = nullptr)
{
    if (diff.isNull())
    {
        return 0;
    }

    int count = 0;
    const QDomNodeList elems = diff.doc().elementsByTagName(tagName);
    for (int i = 0; i < elems.size(); ++i)
    {
        const QDomElement elem = elems.at(i).toElement();
        if (nameAttr == nullptr || elem.attribute("name") == QString(nameAttr))
        {
            ++count;
        }
    }
    return count;
}

} // namespace

Q_DECLARE_METATYPE(NonStreamableStruct)

/// Custom metatype with QDataStream operators: the byte comparison and the
/// hash computation stream the value, so both see the actual content of the
/// struct (unlike NonStreamableStruct, which is type-only).
struct StreamableStruct
{
    int i{0};
    double d{0.0};
};

inline bool
operator==(const StreamableStruct& a, const StreamableStruct& b)
{
    return a.i == b.i && a.d == b.d;
}

QDataStream&
operator<<(QDataStream& stream, const StreamableStruct& value)
{
    return stream << value.i << value.d;
}

QDataStream&
operator>>(QDataStream& stream, StreamableStruct& value)
{
    return stream >> value.i >> value.d;
}

Q_DECLARE_METATYPE(StreamableStruct)

/// This is a test fixture that does a init for each test
class TestGtObjectMementoDiff : public ::testing::Test
{
protected:
    virtual void SetUp()
    {
        // some tests enable externalization on the process-wide manager;
        // remember the state to restore it after each test
        m_externalizationWasEnabled =
            gtExternalizationManager->isExternalizationEnabled();

        obj1.setObjectName("Object1");
        obj1.setFactory(gtObjectFactory);

        obj2.setObjectName("Object2");
        obj2.setFactory(gtObjectFactory);


        if (!gtObjectFactory->knownClass("TestSpecialGtObject"))
        {
            gtObjectFactory->registerClass(
                TestSpecialGtObject::staticMetaObject,
                QStringLiteral("UnitTest"));
        }
    }

    virtual void TearDown()
    {
        gtExternalizationManager->enableExternalization(
            m_externalizationWasEnabled);
    }

    TestSpecialGtObject obj1;
    TestSpecialGtObject obj2;
    TestSpecialGtObject obj3;
    TestSpecialGtObject obj4;
    bool m_externalizationWasEnabled{false};
};

TEST_F(TestGtObjectMementoDiff, constructors)
{
    GtObjectMemento memento1;
    GtObjectMemento memento2;

    GtObjectMementoDiff diff(memento1, memento2);

    ASSERT_TRUE(memento1.isNull());
    ASSERT_TRUE(memento2.isNull());
    ASSERT_TRUE(diff.isNull());

    GtObjectMemento memento3 = obj1.toMemento();

    ASSERT_FALSE(memento3.isNull());
}

TEST_F(TestGtObjectMementoDiff, fullHash)
{
    obj1.appendChild(&obj2);

    ASSERT_DOUBLE_EQ(obj2.getDouble(), 0);

    const double fullPrecision = 3.1415926535897932e15;
    // baseline state
    GtObjectMemento baseline = obj2.toMemento();

    // "post-calculation" state holding a high-precision double
    obj2.setDouble(fullPrecision);
    ASSERT_DOUBLE_EQ(obj2.getDouble(), fullPrecision);

    GtObjectMemento full = obj2.toMemento();

    ASSERT_FALSE(baseline.isNull());
    ASSERT_FALSE(full.isNull());

    // simulate the merge-back: diff baseline->result, reset to baseline,
    // then apply the diff to fold the change back into the data model
    GtObjectMementoDiff diff(baseline, full);

    ASSERT_FALSE(diff.isNull());

    obj2.setDouble(0.0);
    ASSERT_DOUBLE_EQ(obj2.getDouble(), 0);

    ASSERT_TRUE(obj2.applyDiff(diff));

    ASSERT_DOUBLE_EQ(obj2.getDouble(), fullPrecision);

    GtObjectMemento merged = obj2.toMemento();
    ASSERT_FALSE(merged.isNull());

    // pre- and post-merge must serialize identically (the reported premise)
    ASSERT_EQ(full.toByteArray().toStdString(),
              merged.toByteArray().toStdString());

    // ...and therefore must carry the same hash
    full.calculateHashes();
    merged.calculateHashes();
    EXPECT_EQ(full.propertyHash(), merged.propertyHash());
    EXPECT_EQ(full.fullHash(), merged.fullHash());
}

TEST_F(TestGtObjectMementoDiff, hasObjectTreeChanges)
{
    GtObjectMemento mem1 = obj1.toMemento();
    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_FALSE(mem1.isNull());
    ASSERT_FALSE(mem2.isNull());

    ASSERT_FALSE(GtObjectMementoDiff(mem1, mem2).hasObjectTreeChanges());

    obj1.appendChild(&obj2);

    mem2 = obj1.toMemento();

    ASSERT_TRUE(GtObjectMementoDiff(mem1, mem2).hasObjectTreeChanges());

    mem1 = obj1.toMemento();

    ASSERT_FALSE(GtObjectMementoDiff(mem1, mem2).hasObjectTreeChanges());

    obj2.setParent(nullptr);

    mem2 = obj1.toMemento();

    ASSERT_TRUE(GtObjectMementoDiff(mem1, mem2).hasObjectTreeChanges());
}

TEST_F(TestGtObjectMementoDiff, differentRoots)
{
    GtObjectMemento memento1  = obj1.toMemento();
    GtObjectMemento memento2 = obj2.toMemento();

    ASSERT_FALSE(memento1.isNull());
    ASSERT_FALSE(memento2.isNull());

    GtObjectMementoDiff diff(memento1, memento2);
    ASSERT_FALSE(diff.isNull());

    QDomElement root = diff.documentElement();
    ASSERT_FALSE(root.isNull());

    ASSERT_STREQ(root.tagName().toStdString().c_str(),
                 "ROOT_ERROR");
}

TEST_F(TestGtObjectMementoDiff, mementosIdentical)
{
    GtObjectMemento mem1 = obj1.toMemento();
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_TRUE(diff.isNull());
}

TEST_F(TestGtObjectMementoDiff, doublePropertyChange)
{
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setDouble(123.4);

    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_FALSE(mem1.isNull());
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    QDomElement root = diff.documentElement();

    // Root Object check
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    ASSERT_FALSE(root.attribute("uuid").isEmpty());
    ASSERT_STREQ(root.attribute("uuid").toStdString().c_str(),
                 obj1.uuid().toStdString().c_str());
    ASSERT_STREQ(root.attribute("name").toStdString().c_str(),
                 obj1.objectName().toStdString().c_str());
    ASSERT_STREQ(root.attribute("class").toStdString().c_str(),
                 obj1.metaObject()->className());

    // property diff check
    QDomElement propChange = root.firstChildElement("diff-property-change");
    ASSERT_FALSE(propChange.isNull());

    QString propName = propChange.attribute("name");
    QString propType = propChange.attribute("type");

    ASSERT_STREQ(propName.toStdString().c_str(), "doubleProp");
    ASSERT_STREQ(propType.toStdString().c_str(), "double");

    QDomElement oldValue = propChange.firstChildElement("oldVal");
    QDomElement newValue = propChange.firstChildElement("newVal");

    ASSERT_FALSE(oldValue.isNull());
    ASSERT_FALSE(newValue.isNull());

    ASSERT_STREQ(newValue.text().toStdString().c_str(), "123.4");
    ASSERT_STREQ(oldValue.text().toStdString().c_str(), "0");

    // apply diff
    obj1.setDouble(0.0);

    ASSERT_DOUBLE_EQ(obj1.getDouble(), 0.0);

    ASSERT_TRUE(obj1.applyDiff(diff));
    ASSERT_FALSE(obj2.applyDiff(diff));

    ASSERT_DOUBLE_EQ(obj1.getDouble(), 123.4);
    ASSERT_DOUBLE_EQ(obj2.getDouble(), 0.0);

    // revert diff
    ASSERT_TRUE(obj1.revertDiff(diff));
    ASSERT_FALSE(obj2.revertDiff(diff));

    ASSERT_DOUBLE_EQ(obj1.getDouble(), 0.0);
    ASSERT_DOUBLE_EQ(obj2.getDouble(), 0.0);
}

TEST_F(TestGtObjectMementoDiff, intPropertyChange)
{
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setInt(2);

    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_FALSE(mem1.isNull());
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    QDomElement root = diff.documentElement();

    //Root Object check
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    ASSERT_FALSE(root.attribute("uuid").isEmpty());
    ASSERT_STREQ(root.attribute("uuid").toStdString().c_str(),
                 obj1.uuid().toStdString().c_str());
    ASSERT_STREQ(root.attribute("name").toStdString().c_str(),
                 obj1.objectName().toStdString().c_str());
    ASSERT_STREQ(root.attribute("class").toStdString().c_str(),
                 obj1.metaObject()->className());


    //property diff check
    QDomElement propChange = root.firstChildElement("diff-property-change");
    ASSERT_FALSE(propChange.isNull());

    QString propName = propChange.attribute("name");
    QString propType = propChange.attribute("type");

    ASSERT_STREQ(propName.toStdString().c_str(), "intProp");
    ASSERT_STREQ(propType.toStdString().c_str(), "int");

    QDomElement oldValue = propChange.firstChildElement("oldVal");
    QDomElement newValue = propChange.firstChildElement("newVal");

    ASSERT_FALSE(oldValue.isNull());
    ASSERT_FALSE(newValue.isNull());

    ASSERT_STREQ(newValue.text().toStdString().c_str(), "2");
    ASSERT_STREQ(oldValue.text().toStdString().c_str(), "0");

    // apply diff
    obj1.setInt(0);

    ASSERT_EQ(obj1.getInt(), 0);

    ASSERT_TRUE(obj1.applyDiff(diff));
    ASSERT_FALSE(obj2.applyDiff(diff));

    ASSERT_EQ(obj1.getInt(), 2);
    ASSERT_EQ(obj2.getInt(), 0);

    // revert diff
    ASSERT_TRUE(obj1.revertDiff(diff));
    ASSERT_FALSE(obj2.revertDiff(diff));

    ASSERT_EQ(obj1.getInt(), 0);
    ASSERT_EQ(obj2.getInt(), 0);
}

TEST_F(TestGtObjectMementoDiff, boolPropertyChange)
{
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setBool(true);

    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_FALSE(mem1.isNull());
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    QDomElement root = diff.documentElement();

    //Root Object check
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    ASSERT_FALSE(root.attribute("uuid").isEmpty());
    ASSERT_STREQ(root.attribute("uuid").toStdString().c_str(),
                 obj1.uuid().toStdString().c_str());
    ASSERT_STREQ(root.attribute("name").toStdString().c_str(),
                 obj1.objectName().toStdString().c_str());
    ASSERT_STREQ(root.attribute("class").toStdString().c_str(),
                 obj1.metaObject()->className());


    //property diff check
    QDomElement propChange = root.firstChildElement("diff-property-change");
    ASSERT_FALSE(propChange.isNull());

    QString propName = propChange.attribute("name");
    QString propType = propChange.attribute("type");

    ASSERT_STREQ(propName.toStdString().c_str(), "boolProp");
    ASSERT_STREQ(propType.toStdString().c_str(), "bool");

    QDomElement oldValue = propChange.firstChildElement("oldVal");
    QDomElement newValue = propChange.firstChildElement("newVal");

    ASSERT_FALSE(oldValue.isNull());
    ASSERT_FALSE(newValue.isNull());

    ASSERT_STREQ(newValue.text().toStdString().c_str(), "true");
    ASSERT_STREQ(oldValue.text().toStdString().c_str(), "false");

    // apply diff
    obj1.setBool(false);

    ASSERT_FALSE(obj1.getBool());

    ASSERT_TRUE(obj1.applyDiff(diff));
    ASSERT_FALSE(obj2.applyDiff(diff));

    ASSERT_TRUE(obj1.getBool());
    ASSERT_FALSE(obj2.getBool());

    // revert diff
    ASSERT_TRUE(obj1.revertDiff(diff));
    ASSERT_FALSE(obj2.revertDiff(diff));

    ASSERT_FALSE(obj1.getBool());
    ASSERT_FALSE(obj2.getBool());
}

TEST_F(TestGtObjectMementoDiff, stringPropertyChange)
{
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setString("testString");

    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_FALSE(mem1.isNull());
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    QDomElement root = diff.documentElement();

    //Root Object check
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    ASSERT_FALSE(root.attribute("uuid").isEmpty());
    ASSERT_STREQ(root.attribute("uuid").toStdString().c_str(),
                 obj1.uuid().toStdString().c_str());
    ASSERT_STREQ(root.attribute("name").toStdString().c_str(),
                 obj1.objectName().toStdString().c_str());
    ASSERT_STREQ(root.attribute("class").toStdString().c_str(),
                 obj1.metaObject()->className());


    //property diff check
    QDomElement propChange = root.firstChildElement("diff-property-change");
    ASSERT_FALSE(propChange.isNull());

    QString propName = propChange.attribute("name");
    QString propType = propChange.attribute("type");

    ASSERT_STREQ(propName.toStdString().c_str(), "strProp");
    ASSERT_STREQ(propType.toStdString().c_str(), "QString");

    QDomElement oldValue = propChange.firstChildElement("oldVal");
    QDomElement newValue = propChange.firstChildElement("newVal");

    ASSERT_FALSE(oldValue.isNull());
    ASSERT_FALSE(newValue.isNull());

    ASSERT_STREQ(newValue.text().toStdString().c_str(), "testString");
    ASSERT_STREQ(oldValue.text().toStdString().c_str(), "Test");

    // apply diff
    obj1.setString("Test");

    ASSERT_STREQ(obj1.getString().toStdString().c_str(), "Test");

    ASSERT_TRUE(obj1.applyDiff(diff));
    ASSERT_FALSE(obj2.applyDiff(diff));

    ASSERT_STREQ(obj1.getString().toStdString().c_str(), "testString");
    ASSERT_STREQ(obj2.getString().toStdString().c_str(), "Test");

    // revert diff
    ASSERT_TRUE(obj1.revertDiff(diff));
    ASSERT_FALSE(obj2.revertDiff(diff));

    ASSERT_STREQ(obj1.getString().toStdString().c_str(), "Test");
    ASSERT_STREQ(obj2.getString().toStdString().c_str(), "Test");
}

TEST_F(TestGtObjectMementoDiff, objectAdd)
{
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.appendChild(&obj2);

    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_FALSE(mem1.isNull());
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    QDomElement root = diff.documentElement();

    //Root Object check
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    ASSERT_FALSE(root.attribute("uuid").isEmpty());
    ASSERT_STREQ(root.attribute("uuid").toStdString().c_str(),
                 obj1.uuid().toStdString().c_str());
    ASSERT_STREQ(root.attribute("name").toStdString().c_str(),
                 obj1.objectName().toStdString().c_str());
    ASSERT_STREQ(root.attribute("class").toStdString().c_str(),
                 obj1.metaObject()->className());

    //property diff check
    QDomElement objAdd = root.firstChildElement("diff-object-add");
    ASSERT_FALSE(objAdd.isNull());

    QDomElement indChanged = root.firstChildElement("diff-index-changed");
    ASSERT_TRUE(indChanged.isNull());

    QDomElement addedObject = objAdd.firstChildElement("object");
    ASSERT_FALSE(addedObject.isNull());

    ASSERT_STREQ(addedObject.attribute("uuid").toStdString().c_str(),
                 obj2.uuid().toStdString().c_str());
    ASSERT_STREQ(addedObject.attribute("name").toStdString().c_str(),
                 obj2.objectName().toStdString().c_str());
    ASSERT_STREQ(addedObject.attribute("class").toStdString().c_str(),
                 obj2.metaObject()->className());

    GtObjectMemento addMemento(addedObject);

    ASSERT_STREQ(addMemento.uuid().toStdString().c_str(),
                 obj2.toMemento().uuid().toStdString().c_str());

    ASSERT_STREQ(addMemento.className().toStdString().c_str(),
                 obj2.toMemento().className().toStdString().c_str());

    // apply diff
    obj2.setParent(nullptr);

    ASSERT_TRUE(obj1.applyDiff(diff));

    GtObjectMemento mem3 = obj1.toMemento();

    ASSERT_TRUE(GtObjectMementoDiff(mem2, mem3).isNull());

    // revert diff
    ASSERT_TRUE(obj1.revertDiff(diff));

    mem2 = obj1.toMemento();

    diff = GtObjectMementoDiff(mem1, mem2);

    ASSERT_TRUE(diff.isNull());
}

TEST_F(TestGtObjectMementoDiff, objectRemove)
{
    GtObjectMemento mem0 = obj1.toMemento();

    ASSERT_TRUE(obj1.findDirectChildren<TestSpecialGtObject*>().size() == 0);

    TestSpecialGtObject* newTestObj = new TestSpecialGtObject();

    obj1.appendChild(newTestObj);

    ASSERT_TRUE(obj1.findDirectChildren<TestSpecialGtObject*>().size() == 1);

    GtObjectMemento mem1 = obj1.toMemento();
    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_FALSE(mem0.isNull());
    ASSERT_FALSE(mem1.isNull());

    GtObjectMementoDiff diff(mem1, mem0);

    ASSERT_FALSE(diff.isNull());

    QDomElement root = diff.documentElement();

    //Root Object check
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    ASSERT_FALSE(root.attribute("uuid").isEmpty());
    ASSERT_STREQ(root.attribute("uuid").toStdString().c_str(),
                 obj1.uuid().toStdString().c_str());
    ASSERT_STREQ(root.attribute("name").toStdString().c_str(),
                 obj1.objectName().toStdString().c_str());
    ASSERT_STREQ(root.attribute("class").toStdString().c_str(),
                 obj1.metaObject()->className());

    // Removed Object Node Check
    QDomElement objRem = root.firstChildElement("diff-object-remove");
    ASSERT_FALSE(objRem.isNull());

    QDomElement indChanged = root.firstChildElement("diff-index-changed");
    ASSERT_TRUE(indChanged.isNull());

    QDomElement removedObject = objRem.firstChildElement("object");
    ASSERT_FALSE(removedObject.isNull());

    ASSERT_STREQ(removedObject.attribute("uuid").toStdString().c_str(),
                 newTestObj->uuid().toStdString().c_str());
    ASSERT_STREQ(removedObject.attribute("name").toStdString().c_str(),
                 newTestObj->objectName().toStdString().c_str());
    ASSERT_STREQ(removedObject.attribute("class").toStdString().c_str(),
                 newTestObj->metaObject()->className());

    GtObjectMemento remMemento(removedObject);

    ASSERT_STREQ(remMemento.uuid().toStdString().c_str(),
                 newTestObj->toMemento().uuid().toStdString().c_str());

    ASSERT_STREQ(remMemento.className().toStdString().c_str(),
                 newTestObj->toMemento().className().toStdString().c_str());

//     apply diff
    ASSERT_TRUE(obj1.applyDiff(diff));

    ASSERT_TRUE(obj1.findDirectChildren<TestSpecialGtObject*>().size() == 0);

    mem1 = obj1.toMemento();

    ASSERT_TRUE(GtObjectMementoDiff(mem0, mem1).isNull());

//     revert diff
    ASSERT_TRUE(obj1.revertDiff(diff));

    ASSERT_TRUE(obj1.findDirectChildren<TestSpecialGtObject*>().size() == 1);

    mem1 = obj1.toMemento();

    ASSERT_TRUE(GtObjectMementoDiff(mem1, mem2).isNull());

}

TEST_F(TestGtObjectMementoDiff, indexChecks)
{
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.appendChild(&obj2);
    obj1.appendChild(&obj3);

    ASSERT_TRUE(obj1.insertChild(1, &obj4));

    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_FALSE(mem1.isNull());
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    QDomElement root = diff.documentElement();

    //Adding and inserting elements
    QDomElement objAdd1 = root.firstChildElement("diff-object-add");
    QDomElement objAdd2 = objAdd1.nextSiblingElement("diff-object-add");
    QDomElement objAdd3 = objAdd2.nextSiblingElement("diff-object-add");

    ASSERT_FALSE(objAdd1.isNull());
    ASSERT_FALSE(objAdd2.isNull());
    ASSERT_FALSE(objAdd3.isNull());

    ASSERT_STREQ(objAdd1.attribute("index").toStdString().c_str(), "0");
    ASSERT_STREQ(objAdd1.firstChildElement("object").attribute("uuid")
                 .toStdString().c_str(), obj2.uuid().toStdString().c_str());

    ASSERT_STREQ(objAdd2.attribute("index").toStdString().c_str(), "1");
    ASSERT_STREQ(objAdd2.firstChildElement("object").attribute("uuid")
                 .toStdString().c_str(), obj4.uuid().toStdString().c_str());

    ASSERT_STREQ(objAdd3.attribute("index").toStdString().c_str(), "2");
    ASSERT_STREQ(objAdd3.firstChildElement("object").attribute("uuid")
                 .toStdString().c_str(), obj3.uuid().toStdString().c_str());

    obj2.setParent(nullptr);
    obj3.setParent(nullptr);
    obj4.setParent(nullptr);

    ASSERT_TRUE(obj1.applyDiff(diff));

    QList<TestSpecialGtObject*> children =
            obj1.findDirectChildren<TestSpecialGtObject*>();

    ASSERT_TRUE(children.size() == 3);

    ASSERT_STREQ(children.first()->uuid().toStdString().c_str(),
            obj2.uuid().toStdString().c_str());
    ASSERT_STREQ(children[1]->uuid().toStdString().c_str(),
            obj4.uuid().toStdString().c_str());
    ASSERT_STREQ(children.last()->uuid().toStdString().c_str(),
            obj3.uuid().toStdString().c_str());

    ASSERT_TRUE(obj1.revertDiff(diff));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();

    ASSERT_TRUE(children.isEmpty());

    obj2.setParent(nullptr);
    obj3.setParent(nullptr);
    obj4.setParent(nullptr);


    //Removing elements
    obj1.appendChild(&obj2);
    obj1.appendChild(&obj3);

    TestSpecialGtObject* newTestObj = new TestSpecialGtObject();

    ASSERT_TRUE(obj1.insertChild(1, newTestObj));

    mem2 = obj1.toMemento();

    ASSERT_FALSE(mem2.isNull());

    newTestObj->setParent(nullptr);

    GtObjectMemento mem3 = obj1.toMemento();

    diff = GtObjectMementoDiff(mem2, mem3);

    ASSERT_TRUE(obj1.insertChild(1, newTestObj));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();

    ASSERT_TRUE(children.size() == 3);

    ASSERT_STREQ(children.first()->uuid().toStdString().c_str(),
            obj2.uuid().toStdString().c_str());
    ASSERT_STREQ(children[1]->uuid().toStdString().c_str(),
            newTestObj->uuid().toStdString().c_str());
    ASSERT_STREQ(children.last()->uuid().toStdString().c_str(),
            obj3.uuid().toStdString().c_str());

    root = diff.documentElement();
    QDomElement objRem = root.firstChildElement("diff-object-remove");

    ASSERT_FALSE(objRem.isNull());
    ASSERT_STREQ(objRem.attribute("index").toStdString().c_str(), "1");
    ASSERT_STREQ(objRem.firstChildElement("object").attribute("uuid")
                 .toStdString().c_str(), newTestObj->uuid().toStdString().c_str());


    ASSERT_TRUE(obj1.applyDiff(diff));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();

    ASSERT_TRUE(children.size() == 2);

    ASSERT_STREQ(children.first()->uuid().toStdString().c_str(),
            obj2.uuid().toStdString().c_str());
    ASSERT_STREQ(children.last()->uuid().toStdString().c_str(),
            obj3.uuid().toStdString().c_str());
}

TEST_F(TestGtObjectMementoDiff, moreIndexChecks)
{
    qDebug() << "moreIndexChecks";

    // create some test objects
    TestSpecialGtObject* tobj2 = new TestSpecialGtObject();
    tobj2->setObjectName("O2");
    QString uuid2 = tobj2->uuid();
    TestSpecialGtObject* tobj3 = new TestSpecialGtObject();
    tobj3->setObjectName("O3");
    QString uuid3 = tobj3->uuid();
    TestSpecialGtObject* tobj4 = new TestSpecialGtObject();
    tobj4->setObjectName("O4");
    QString uuid4 = tobj4->uuid();
    TestSpecialGtObject* tobj5 = new TestSpecialGtObject();
    tobj5->setObjectName("O5");
    QString uuid5 = tobj5->uuid();
    TestSpecialGtObject* tobj6 = new TestSpecialGtObject();
    tobj6->setObjectName("O6");
    QString uuid6 = tobj6->uuid();

    // base object is obj1
    GtObjectMemento mem1 = obj1.toMemento();
    ASSERT_FALSE(mem1.isNull());

    obj1.appendChild(tobj2);
    obj1.appendChild(tobj3);
    ASSERT_TRUE(obj1.insertChild(1, tobj4));

    QList<TestSpecialGtObject*> children =
            obj1.findDirectChildren<TestSpecialGtObject*>();
    QStringList ids;
    ids << "O2" << "O4" << "O3";
    QStringList uuids;
    uuids << uuid2 << uuid4 << uuid3;

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }

    GtObjectMemento mem2 = obj1.toMemento();
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_FALSE(diff.isNull());
    qDebug() << "moreIndexChecks diff:";
    qDebug() << diff.toByteArray();

    // add and remove multiple children at once
    tobj2->setParent(nullptr);
    delete tobj2;
    ASSERT_TRUE(obj1.insertChild(2, tobj5));
    obj1.appendChild(tobj6);

    children = obj1.findDirectChildren<TestSpecialGtObject*>();
    ids.clear();
    ids << "O4" << "O3" << "O5" << "O6";
    uuids.clear();
    uuids << uuid4 << uuid3 << uuid5 << uuid6;

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }

    GtObjectMemento mem3 = obj1.toMemento();
    ASSERT_FALSE(mem3.isNull());

    GtObjectMementoDiff diff2(mem2, mem3);
    ASSERT_FALSE(diff2.isNull());
    qDebug() << "moreIndexChecks diff2:";
    qDebug() << diff2.toByteArray();

    // revert once
    ASSERT_TRUE(obj1.revertDiff(diff2));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();
    ids.clear();
    ids << "O2" << "O4" << "O3";
    uuids.clear();
    uuids << uuid2 << uuid4 << uuid3;

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }


    // check result
    GtObjectMemento mem2_ = obj1.toMemento();
    ASSERT_FALSE(mem2_.isNull());
    GtObjectMementoDiff empty2(mem2,mem2_);
    qDebug() << "moreIndexChecks revert diff2:";
    qDebug() << empty2.toByteArray();
    ASSERT_TRUE(empty2.isNull()); // isNull is true if indices are the same, toByteArray can be empty anyway...

    // revert twice
    ASSERT_TRUE(obj1.revertDiff(diff));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();

    ASSERT_TRUE(children.isEmpty());

    // check result
    GtObjectMemento mem1_ = obj1.toMemento();
    ASSERT_FALSE(mem1_.isNull());
    GtObjectMementoDiff empty1(mem1,mem1_);
    qDebug() << "moreIndexChecks revert diff:";
    qDebug() << empty1.toByteArray();
    ASSERT_TRUE(empty1.isNull()); // isNull is true if indices are the same, toByteArray can be empty anyway...

    // redo once
    ASSERT_TRUE(obj1.applyDiff(diff));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();
    ids.clear();
    ids << "O2" << "O4" << "O3";
    uuids.clear();
    uuids << uuid2 << uuid4 << uuid3;

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }

    // check result
    GtObjectMemento mem2__ = obj1.toMemento();
    ASSERT_FALSE(mem2__.isNull());
    GtObjectMementoDiff empty2_(mem2,mem2__);
    qDebug() << "moreIndexChecks reapply diff:";
    qDebug() << empty2_.toByteArray();
    ASSERT_TRUE(empty2_.isNull()); // isNull is true if indices are the same, toByteArray can be empty anyway...

    // redo twice
    ASSERT_TRUE(obj1.applyDiff(diff2));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();
    ids.clear();
    ids << "O4" << "O3" << "O5" << "O6";
    uuids.clear();
    uuids << uuid4 << uuid3 << uuid5 << uuid6;

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }

    // check result
    GtObjectMemento mem3_ = obj1.toMemento();
    ASSERT_FALSE(mem3_.isNull());
    GtObjectMementoDiff empty3(mem3,mem3_);
    qDebug() << "moreIndexChecks reapply diff2:";
    qDebug() << empty3.toByteArray();
    //qDebug() << "moreIndexChecks mem3:";
    //qDebug() << mem3.toByteArray();
    //qDebug() << "moreIndexChecks mem3_:";
    //qDebug() << mem3_.toByteArray();
    ASSERT_TRUE(empty3.isNull()); // isNull is true if indices are the same, toByteArray can be empty anyway...
}

TEST_F(TestGtObjectMementoDiff, undoRedoIndexChecks)
{
    qDebug() << "undoRedoIndexChecks";
    // create some test objects
    TestSpecialGtObject* tobj2 = new TestSpecialGtObject();
    tobj2->setObjectName("O2");
    TestSpecialGtObject* tobj3 = new TestSpecialGtObject();
    tobj3->setObjectName("O3");
    TestSpecialGtObject* tobj4 = new TestSpecialGtObject();
    tobj4->setObjectName("O4");
    TestSpecialGtObject* tobj5 = new TestSpecialGtObject();
    tobj5->setObjectName("O5");
    TestSpecialGtObject* tobj6 = new TestSpecialGtObject();
    tobj6->setObjectName("O6");

    obj1.appendChild(tobj2);
    obj1.appendChild(tobj3);
    obj1.appendChild(tobj4);
    obj1.appendChild(tobj5);
    obj1.appendChild(tobj6);

    QList<TestSpecialGtObject*> children =
            obj1.findDirectChildren<TestSpecialGtObject*>();
    QStringList ids;
    ids << "O2" << "O3" << "O4" << "O5" << "O6";
    QStringList uuids;
    uuids << tobj2->uuid() << tobj3->uuid() << tobj4->uuid() <<
             tobj5->uuid() << tobj6->uuid();

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }

//    // base object is obj1
    GtObjectMemento mem1 = obj1.toMemento();
    ASSERT_FALSE(mem1.isNull());

    auto cobj = mem1.restore_unique<TestSpecialGtObject>(gtObjectFactory);

    ASSERT_TRUE(cobj != nullptr);

    children = cobj->findDirectChildren<TestSpecialGtObject*>();

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }

    qDeleteAll(children);

    children = cobj->findDirectChildren<TestSpecialGtObject*>();

    ASSERT_TRUE(children.isEmpty());

    tobj2 = new TestSpecialGtObject();
    tobj2->setObjectName("O2");
    tobj3 = new TestSpecialGtObject();
    tobj3->setObjectName("O3");
    tobj4 = new TestSpecialGtObject();
    tobj4->setObjectName("O4");
    tobj5 = new TestSpecialGtObject();
    tobj5->setObjectName("O5");
    tobj6 = new TestSpecialGtObject();
    tobj6->setObjectName("O6");

    cobj->appendChild(tobj2);
    cobj->appendChild(tobj3);
    cobj->appendChild(tobj4);
    cobj->appendChild(tobj5);
    cobj->appendChild(tobj6);

    children = cobj->findDirectChildren<TestSpecialGtObject*>();

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STRNE(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }

    GtObjectMemento mem2 = cobj->toMemento();
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    ASSERT_TRUE(obj1.applyDiff(diff));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STRNE(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }

    ASSERT_TRUE(obj1.revertDiff(diff));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }
}

TEST_F(TestGtObjectMementoDiff, moreUndoRedoIndexChecks)
{
    // create some test objects
    TestSpecialGtObject* tobj2 = new TestSpecialGtObject();
    tobj2->setObjectName("O2");
    TestSpecialGtObject* tobj3 = new TestSpecialGtObject();
    tobj3->setObjectName("O3");
    TestSpecialGtObject* tobj4 = new TestSpecialGtObject();
    tobj4->setObjectName("O4");
    TestSpecialGtObject* tobj5 = new TestSpecialGtObject();
    tobj5->setObjectName("O5");
    TestSpecialGtObject* tobj6 = new TestSpecialGtObject();
    tobj6->setObjectName("O6");

    obj1.appendChild(tobj2);
    obj1.appendChild(tobj3);
    obj1.appendChild(tobj4);
    obj1.appendChild(tobj5);
    obj1.appendChild(tobj6);

    QList<TestSpecialGtObject*> children =
            obj1.findDirectChildren<TestSpecialGtObject*>();
    QStringList ids;
    ids << "O2" << "O3" << "O4" << "O5" << "O6";
    QStringList uuids;
    uuids << tobj2->uuid() << tobj3->uuid() << tobj4->uuid() <<
             tobj5->uuid() << tobj6->uuid();

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }

    // base object is obj1
    GtObjectMemento mem1 = obj1.toMemento();
    ASSERT_FALSE(mem1.isNull());

    delete tobj4;
    delete tobj3;

    GtObjectMemento mem2 = obj1.toMemento();
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    ASSERT_TRUE(obj1.revertDiff(diff));

    children = obj1.findDirectChildren<TestSpecialGtObject*>();

    ASSERT_EQ(children.size(), ids.size());

    for (int i = 0; i < children.size(); i++)
    {
        ASSERT_STREQ(children[i]->objectName().toStdString().c_str(),
                     ids[i].toStdString().c_str());
        ASSERT_STREQ(children[i]->uuid().toStdString().c_str(),
                     uuids[i].toStdString().c_str());
    }
}

TEST_F(TestGtObjectMementoDiff, attrChange)
{
    GtObjectMemento mem1 = obj1.toMemento();
    QString oldObjName = obj1.objectName();

    obj1.setObjectName("newObjName");

    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_FALSE(mem1.isNull());
    ASSERT_FALSE(mem2.isNull());

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    QDomElement root = diff.documentElement();

    //Root Object check
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    ASSERT_FALSE(root.attribute("uuid").isEmpty());
    ASSERT_STREQ(root.attribute("uuid").toStdString().c_str(),
                 obj1.uuid().toStdString().c_str());
    ASSERT_STREQ(root.attribute("name").toStdString().c_str(),
                 oldObjName.toStdString().c_str());
    ASSERT_STREQ(root.attribute("class").toStdString().c_str(),
                 obj1.metaObject()->className());

    //attribute diff check
    QDomElement attrChange = root.firstChildElement("diff-attribute-change");
    ASSERT_FALSE(attrChange.isNull());

    QDomElement oldValue = attrChange.firstChildElement("oldVal");
    ASSERT_FALSE(oldValue.isNull());

    QDomElement newValue = attrChange.firstChildElement("newVal");
    ASSERT_FALSE(newValue.isNull());

    ASSERT_STREQ(oldValue.text().toStdString().c_str(),
                 oldObjName.toStdString().c_str());

    ASSERT_STREQ(newValue.text().toStdString().c_str(), "newObjName");
}

TEST_F(TestGtObjectMementoDiff, appendDiff)
{
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.appendChild(&obj2);

    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    GtObjectMementoDiff diff0(mem1, mem2);

    ASSERT_EQ(diff.numberOfDiffSteps(), 1);
    ASSERT_EQ(diff0.numberOfDiffSteps(), 1);

    // empty diff
    GtObjectMementoDiff diff2;

    ASSERT_FALSE(diff.appendDiff(diff2));
    ASSERT_EQ(diff.numberOfDiffSteps(), 1);
    ASSERT_EQ(diff2.numberOfDiffSteps(), 0);

    diff2 << diff;

    ASSERT_EQ(diff2.numberOfDiffSteps(), 1);

    // full diff
    obj2.setParent(nullptr);
    obj1.setDouble(47);

    GtObjectMementoDiff diff3(mem1, obj1.toMemento());

    ASSERT_TRUE(diff.appendDiff(diff3));
    ASSERT_EQ(diff.numberOfDiffSteps(), 2);

    // streaming operator
    diff0 << diff3;
    ASSERT_EQ(diff0.numberOfDiffSteps(), 2);
}

TEST_F(TestGtObjectMementoDiff, numberOfDiffSteps)
{
    TestSpecialGtObject obj3;
    TestSpecialGtObject obj4;
    TestSpecialGtObject obj5;

    obj1.appendChild(&obj2);
    obj2.appendChild(&obj3);

    GtObjectMemento mem1 = obj1.toMemento();
    GtObjectMemento mem2 = obj1.toMemento();

    ASSERT_EQ(GtObjectMementoDiff(mem1, mem2).numberOfDiffSteps(), 0);


    obj2.appendChild(&obj4);

    mem2 = obj1.toMemento();

    ASSERT_EQ(GtObjectMementoDiff(mem1, mem2).numberOfDiffSteps(), 1);

    obj3.appendChild(&obj5);

    GtObjectMemento mem3 = obj1.toMemento();

    ASSERT_EQ(GtObjectMementoDiff(mem1, mem3).numberOfDiffSteps(), 2);
}

TEST_F(TestGtObjectMementoDiff, objectAddBranch)
{
    GtObjectMementoDiff diff = GtObjectMementoDiff::objectAddBranch(&obj2,
                                                                    &obj1);

    ASSERT_FALSE(diff.isNull());
}

TEST_F(TestGtObjectMementoDiff, objectRemoveBranch)
{
    GtObjectMementoDiff diff = GtObjectMementoDiff::objectRemoveBranch(&obj2,
                                                                       &obj1);

    ASSERT_FALSE(diff.isNull());
}

TEST_F(TestGtObjectMementoDiff, doublePropertyListChange)
{
    ASSERT_EQ(obj1.getDoubleVec().size(), 0);

    GtObjectMemento mem1 = obj1.toMemento();
    obj1.setDoubleVec(QVector<double>() << 0.1 << 0.2);

    ASSERT_EQ(obj1.getDoubleVec().size(), 2);

    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    obj1.setDoubleVec(QVector<double>() << 0.3 << 0.4 << 0.5);

    ASSERT_EQ(obj1.getDoubleVec().size(), 3);

    GtObjectMemento mem3 = obj1.toMemento();

    GtObjectMementoDiff diff2(mem2, mem3);

    ASSERT_FALSE(diff2.isNull());
}

TEST_F(TestGtObjectMementoDiff, objectNameChange)
{
    obj1.setObjectName("before");
    ASSERT_STREQ(obj1.objectName().toStdString().c_str(), "before");
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setObjectName("after");
    ASSERT_STREQ(obj1.objectName().toStdString().c_str(), "after");
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());
    ASSERT_TRUE(obj1.revertDiff(diff));
    ASSERT_STREQ(obj1.objectName().toStdString().c_str(), "before");
    ASSERT_TRUE(obj1.applyDiff(diff));
    ASSERT_STREQ(obj1.objectName().toStdString().c_str(), "after");
}

TEST_F(TestGtObjectMementoDiff, childChildRedoUndo)
{
    obj1.setObjectName("O1");

    TestSpecialGtObject* tobj2 = new TestSpecialGtObject();
    tobj2->setObjectName("O2");
    obj1.appendChild(tobj2);

    TestSpecialGtObject* tobj3 = new TestSpecialGtObject();
    tobj3->setObjectName("O3");
    obj1.appendChild(tobj3);

    TestSpecialGtObject* tobj4 = new TestSpecialGtObject();
    tobj4->setObjectName("O4");
    tobj3->appendChild(tobj4);

    GtObjectList o1Childs = obj1.findDirectChildren<GtObject*>();
    GtObjectList o3Childs = tobj3->findDirectChildren<GtObject*>();

    ASSERT_FALSE(o1Childs.isEmpty());
    ASSERT_FALSE(o3Childs.isEmpty());

    ASSERT_EQ(o1Childs.size(), 2);
    ASSERT_EQ(o3Childs.size(), 1);

    ASSERT_STREQ(o1Childs[0]->objectName().toStdString().c_str(), "O2");
    ASSERT_STREQ(o1Childs[1]->objectName().toStdString().c_str(), "O3");
    ASSERT_STREQ(o3Childs[0]->objectName().toStdString().c_str(), "O4");

    GtObjectMemento mem1 = obj1.toMemento();

    tobj4->setParent(nullptr);
    obj1.appendChild(tobj4);

    o1Childs = obj1.findDirectChildren<GtObject*>();
    o3Childs = tobj3->findDirectChildren<GtObject*>();

    ASSERT_FALSE(o1Childs.isEmpty());
    ASSERT_TRUE(o3Childs.isEmpty());

    ASSERT_EQ(o1Childs.size(), 3);

    ASSERT_STREQ(o1Childs[0]->objectName().toStdString().c_str(), "O2");
    ASSERT_STREQ(o1Childs[1]->objectName().toStdString().c_str(), "O3");
    ASSERT_STREQ(o1Childs[2]->objectName().toStdString().c_str(), "O4");

    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());
    ASSERT_TRUE(obj1.revertDiff(diff));

    o1Childs = obj1.findDirectChildren<GtObject*>();
    o3Childs = tobj3->findDirectChildren<GtObject*>();

    ASSERT_FALSE(o1Childs.isEmpty());
    ASSERT_FALSE(o3Childs.isEmpty());

    ASSERT_EQ(o1Childs.size(), 2);
    ASSERT_EQ(o3Childs.size(), 1);

    ASSERT_STREQ(o1Childs[0]->objectName().toStdString().c_str(), "O2");
    ASSERT_STREQ(o1Childs[1]->objectName().toStdString().c_str(), "O3");
    ASSERT_STREQ(o3Childs[0]->objectName().toStdString().c_str(), "O4");

    ASSERT_TRUE(obj1.applyDiff(diff));

    o1Childs = obj1.findDirectChildren<GtObject*>();
    o3Childs = tobj3->findDirectChildren<GtObject*>();

    ASSERT_FALSE(o1Childs.isEmpty());
    ASSERT_TRUE(o3Childs.isEmpty());

    ASSERT_EQ(o1Childs.size(), 3);

    ASSERT_STREQ(o1Childs[0]->objectName().toStdString().c_str(), "O2");
    ASSERT_STREQ(o1Childs[1]->objectName().toStdString().c_str(), "O3");
    ASSERT_STREQ(o1Childs[2]->objectName().toStdString().c_str(), "O4");
}

TEST_F(TestGtObjectMementoDiff, childIndexChanges)
{
    // create some test objects
    TestSpecialGtObject* tobj2 = new TestSpecialGtObject();
    tobj2->setObjectName("O2");
    obj1.appendChild(tobj2);
    TestSpecialGtObject* tobj3 = new TestSpecialGtObject();
    tobj3->setObjectName("O3");
    obj1.appendChild(tobj3);
    TestSpecialGtObject* tobj4 = new TestSpecialGtObject();
    tobj4->setObjectName("O4");
    obj1.appendChild(tobj4);

    GtObjectList childs = obj1.findDirectChildren<GtObject*>();

    ASSERT_EQ(childs.size(), 3);

    ASSERT_STREQ(childs[0]->objectName().toStdString().c_str(), "O2");
    ASSERT_STREQ(childs[1]->objectName().toStdString().c_str(), "O3");
    ASSERT_STREQ(childs[2]->objectName().toStdString().c_str(), "O4");

    GtObjectMemento mem1 = obj1.toMemento();

    tobj3->setParent(nullptr);
    tobj4->setParent(nullptr);

    obj1.appendChild(tobj4);
    obj1.appendChild(tobj3);

    childs = obj1.findDirectChildren<GtObject*>();

    ASSERT_EQ(childs.size(), 3);

    ASSERT_STREQ(childs[0]->objectName().toStdString().c_str(), "O2");
    ASSERT_STREQ(childs[1]->objectName().toStdString().c_str(), "O4");
    ASSERT_STREQ(childs[2]->objectName().toStdString().c_str(), "O3");

    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());
    ASSERT_TRUE(obj1.revertDiff(diff));

    childs = obj1.findDirectChildren<GtObject*>();

    ASSERT_EQ(childs.size(), 3);

    ASSERT_STREQ(childs[0]->objectName().toStdString().c_str(), "O2");
    ASSERT_STREQ(childs[1]->objectName().toStdString().c_str(), "O3");
    ASSERT_STREQ(childs[2]->objectName().toStdString().c_str(), "O4");

    ASSERT_TRUE(obj1.applyDiff(diff));

    childs = obj1.findDirectChildren<GtObject*>();

    ASSERT_EQ(childs.size(), 3);

    ASSERT_STREQ(childs[0]->objectName().toStdString().c_str(), "O2");
    ASSERT_STREQ(childs[1]->objectName().toStdString().c_str(), "O4");
    ASSERT_STREQ(childs[2]->objectName().toStdString().c_str(), "O3");
}

TEST_F(TestGtObjectMementoDiff, fastPathDeepTreeIdentical)
{
    obj1.appendChild(&obj3);
    obj3.appendChild(&obj4);

    GtObjectMemento mem1 = obj1.toMemento();
    GtObjectMemento mem2 = obj1.toMemento();

    // sanity: the memento really contains a 3-level tree
    ASSERT_EQ(mem1.childObjects.size(), 1);
    ASSERT_EQ(mem1.childObjects[0].childObjects.size(), 1);

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_TRUE(diff.isNull());
    ASSERT_FALSE(GtObjectMementoDiff(mem1, mem2).hasObjectTreeChanges());
}

TEST_F(TestGtObjectMementoDiff, fastPathDeepTreeGrandchildChange)
{
    obj1.appendChild(&obj3);
    obj3.appendChild(&obj4);

    GtObjectMemento mem1 = obj1.toMemento();

    obj4.setDouble(7.5);

    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    // only the grandchild is reported; unchanged ancestors stay out
    ASSERT_EQ(diff.doc().elementsByTagName("object").size(), 1);

    QDomElement root = diff.documentElement();
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    ASSERT_STREQ(root.attribute("uuid").toStdString().c_str(),
                 obj4.uuid().toStdString().c_str());
}

TEST_F(TestGtObjectMementoDiff, fastPathIdenticalChildUnderChangedParent)
{
    obj1.appendChild(&obj3);
    obj3.appendChild(&obj4);

    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setDouble(3.25);

    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_FALSE(diff.isNull());

    // the byte-identical child subtree must not add any diff element
    ASSERT_EQ(diff.doc().elementsByTagName("object").size(), 1);

    QDomElement root = diff.documentElement();
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    ASSERT_STREQ(root.attribute("uuid").toStdString().c_str(),
                 obj1.uuid().toStdString().c_str());
}

TEST_F(TestGtObjectMementoDiff, identicalDoubleListNoDiff)
{
    obj1.setDoubleVec(QVector<double>() << 0.1 << 0.2);

    GtObjectMemento mem1 = obj1.toMemento();
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);

    ASSERT_TRUE(diff.isNull());
}

// ---------------------------------------------------------------------------
// byte-identical memento pairs: empty diff behavior
// ---------------------------------------------------------------------------

/// Identical mementos must produce an empty diff; a changed double property
/// must be reported as a scalar diff-property-change.
TEST_F(TestGtObjectMementoDiff, identicalMementosEmptyDiff)
{
    GtObjectMemento mem1 = obj1.toMemento();
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    EXPECT_TRUE(diff.isNull());

    obj1.setDouble(obj1.getDouble() + 1.0);
    GtObjectMemento mem3 = obj1.toMemento();

    GtObjectMementoDiff diff2(mem1, mem3);
    ASSERT_FALSE(diff2.isNull());
    EXPECT_EQ(diff2.doc().elementsByTagName("object").size(), 1);
    EXPECT_EQ(countDiffElements(diff2, "diff-property-change", "doubleProp"),
              1);
}

/// The memento persistence flags are not diff content: a pair that differs
/// only in SaveAsOwnFile or IsUnresolved must produce an empty diff.
TEST_F(TestGtObjectMementoDiff, persistenceFlagChangeOnlyNoDiff)
{
    GtObjectMemento mem1 = obj1.toMemento();

    GtObjectMemento memSaveAsOwnFile = obj1.toMemento();
    memSaveAsOwnFile.setFlagEnabled(GtObjectMemento::SaveAsOwnFile, true);

    GtObjectMemento memUnresolved = obj1.toMemento();
    memUnresolved.setFlagEnabled(GtObjectMemento::IsUnresolved, true);

    // a flag-only difference produces no diff content
    GtObjectMementoDiff diffSaveAsOwnFile(mem1, memSaveAsOwnFile);
    EXPECT_TRUE(diffSaveAsOwnFile.isNull());
    GtObjectMementoDiff diffUnresolved(mem1, memUnresolved);
    EXPECT_TRUE(diffUnresolved.isNull());
}

/// A double change that only exists in the serialized bit pattern (Qt5's
/// QVariant comparison treats adjacent doubles as equal) must still yield
/// a scalar diff-property-change with old and new values.
TEST_F(TestGtObjectMementoDiff, doubleBitPatternChangeEmitsValues)
{
    obj1.setDouble(1.0);
    GtObjectMemento mem1 = obj1.toMemento();

    // next double above 1.0: differs only in the lowest mantissa bit
    obj1.setDouble(doubleFromBits(0x3ff0000000000001ull));
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_FALSE(diff.isNull());

    EXPECT_EQ(countDiffElements(diff, "diff-property-change", "doubleProp"), 1);

    const QDomElement root = diff.documentElement();
    ASSERT_STREQ(root.tagName().toStdString().c_str(), "object");
    const QDomElement propChange =
        root.firstChildElement("diff-property-change");
    ASSERT_FALSE(propChange.isNull());
    EXPECT_STREQ(propChange.attribute("name").toStdString().c_str(),
                 "doubleProp");
    // old and new values must be present (exact text is not asserted:
    // QString::number may render both doubles identically)
    EXPECT_FALSE(propChange.firstChildElement("oldVal").isNull());
    EXPECT_FALSE(propChange.firstChildElement("newVal").isNull());
}

/// Double properties must be compared strictly by their bit pattern:
/// numerically equal or close values that differ in their bit pattern must
/// never be reported as identical (empty diff, equal full hash).
TEST_F(TestGtObjectMementoDiff, doubleBitwiseEquivalence)
{
    const double inf = std::numeric_limits<double>::infinity();

    struct Case
    {
        const char* name;
        double left;
        double right;
        bool expectRawEq;
    };

    const Case cases[] = {
        // same value, different sign bit
        {"signedZero", 0.0, doubleFromBits(0x8000000000000000ull), false},
        // NaN with identical / differing payload
        {"nanSamePayload", makeNan(1), makeNan(1), true},
        {"nanDiffPayload", makeNan(1), makeNan(2), false},
        // numerically adjacent doubles (fuzzy-equal on Qt5)
        {"fuzzyNear", 1.0, doubleFromBits(0x3ff0000000000001ull), false},
        // different decimal expressions, same encoded double
        {"roundsToSame", 0.1 + 0.2, 0.30000000000000004, true},
        // smallest subnormal vs smallest normal
        {"trueMinVsMinNormal", doubleFromBits(0x0000000000000001ull),
         doubleFromBits(0x0010000000000000ull), false},
        // smallest subnormal vs zero
        {"trueMinVsZero", doubleFromBits(0x0000000000000001ull), 0.0, false},
        // subnormal sign flip
        {"subnormalSignFlip", doubleFromBits(0x0000000000000001ull),
         doubleFromBits(0x8000000000000001ull), false},
        // infinities
        {"posInf", inf, inf, true},
        {"negInf", -inf, -inf, true},
        // infinity vs largest normal
        {"infVsMaxNormal", inf, doubleFromBits(0x7fefffffffffffffull), false},
        {"negInfVsMaxNormal", -inf, doubleFromBits(0xffefffffffffffffull),
         false},
        // largest finite values one ulp apart (fuzzy-equal on Qt5)
        {"fuzzyAtMax", doubleFromBits(0x7fefffffffffffefull),
         doubleFromBits(0x7fefffffffffffffull), false}};

    for (const Case& c : cases)
    {
        SCOPED_TRACE(std::string(c.name));

        obj1.setDouble(c.left);
        GtObjectMemento mem1 = obj1.toMemento();

        obj1.setDouble(c.right);
        GtObjectMemento mem2 = obj1.toMemento();

        const bool rawEq = doubleBits(c.left) == doubleBits(c.right);
        EXPECT_EQ(rawEq, c.expectRawEq);

        GtObjectMementoDiff diff(mem1, mem2);
        EXPECT_EQ(diff.isNull(), rawEq);

        // the hash verdict must agree with the diff verdict: doubles are
        // hashed via their QDataStream byte representation, so the bit
        // pattern is distinguished exactly like in the diff
        mem1.calculateHashes();
        mem2.calculateHashes();
        EXPECT_EQ(mem1.fullHash() == mem2.fullHash(), rawEq);

        // The scalar branch of the diff emits old/new values exactly when
        // the property values differ byte-wise (version independent),
        // which is equivalent to the bitwise inequality above.
        const int expectedChanges = rawEq ? 0 : 1;
        EXPECT_EQ(countDiffElements(diff, "diff-property-change", "doubleProp"),
                  expectedChanges);
    }
}

/// List property detection is byte-based (version independent): a sign bit
/// flip inside a double list must be detected although Qt's QVariant
/// comparison treats 0.0 and -0.0 as equal.
TEST_F(TestGtObjectMementoDiff, doubleListSignedZeroChange)
{
    obj1.setDoubleVec(QVector<double>() << 0.0);
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setDoubleVec(QVector<double>()
                      << doubleFromBits(0x8000000000000000ull));
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_FALSE(diff.isNull());

    EXPECT_EQ(countDiffElements(diff, "diff-propertylist-change", "dVec"), 1);
    EXPECT_EQ(countDiffElements(diff, "diff-property-change"), 0);
}

/// "ab","c" and "a","bc" collide in the property hash (per-element toUtf8
/// without separator) while the byte-based comparison distinguishes them:
/// the diff must not treat the pair as identical.
TEST_F(TestGtObjectMementoDiff, stringListHashCollisionDetected)
{
    obj1.stringList = QStringList() << "ab" << "c";
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.stringList = QStringList() << "a" << "bc";
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_FALSE(diff.isNull());
    EXPECT_EQ(countDiffElements(diff, "diff-propertylist-change", "strList"),
              1);

    // the hash collision is still observable on the hash level
    mem1.calculateHashes();
    mem2.calculateHashes();
    EXPECT_EQ(mem1.fullHash(), mem2.fullHash());
}

/// A user metatype without a QDataStream operator is stored as generic
/// type-only bytes: both mementos carry the same bytes and the diff must
/// stay empty, although the stored values are not recoverable.
TEST_F(TestGtObjectMementoDiff, customUnstreamableMetatype)
{
#if !defined(NDEBUG)
    // Qt5 asserts inside QVariant::save for user types without a stream
    // operator; the assert aborts the whole runner in debug builds.
    GTEST_SKIP() << "requires a release build (NDEBUG)";
#endif

    obj1.setVariant(QVariant::fromValue(NonStreamableStruct{1, 1.5}));
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setVariant(QVariant::fromValue(NonStreamableStruct{2, 2.5}));
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    EXPECT_TRUE(diff.isNull());

    mem1.calculateHashes();
    mem2.calculateHashes();
    EXPECT_EQ(mem1.fullHash(), mem2.fullHash());
}

/// Two mementos of an externalized object in the unfetched state (only
/// externalization meta data, no values) must produce no diff without any
/// fetch.
TEST_F(TestGtObjectMementoDiff, externalizedMementosIdenticalStateNoFetch)
{
    if (!gtObjectFactory->knownClass("TestExternalizedObject"))
    {
        gtObjectFactory->registerClass(GT_METADATA(TestExternalizedObject),
                                       QStringLiteral("UnitTest"));
    }
    gtExternalizationManager->enableExternalization(true);

    auto extObj = std::make_unique<TestExternalizedObject>();
    extObj->setObjectName("TestObject");

    // fetch the initial data and externalize it: the object is left in the
    // unfetched state carrying only the externalization meta data
    {
        auto data = extObj->fetchData();
        data.setValues(QVector<double>() << 1.0);
        data.setParams(QStringList() << "p1");
        ASSERT_TRUE(data.isValid());
    }

    ASSERT_TRUE(extObj->externalize());
    ASSERT_FALSE(extObj->isFetched());

    GtObjectMemento mem1 = extObj->toMemento();
    GtObjectMemento mem2 = extObj->toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    EXPECT_TRUE(diff.isNull());

    mem1.calculateHashes();
    mem2.calculateHashes();
    EXPECT_EQ(mem1.fullHash(), mem2.fullHash());

    // the memento must carry the externalization info
    const auto info = mem1.externalizationInfo(*gtObjectFactory);
    EXPECT_TRUE(info.isExternalizedObject());
    EXPECT_FALSE(info.isFetched);
    EXPECT_EQ(info.hash, extObj->extHash());
}

/// Left memento unfetched (stale), right memento fetched with new values:
/// the diff must fetch the left side and report exactly the changed values
/// list.
TEST_F(TestGtObjectMementoDiff, externalizedMementosChangedStateFetchesLeft)
{
    if (!gtObjectFactory->knownClass("TestExternalizedObject"))
    {
        gtObjectFactory->registerClass(GT_METADATA(TestExternalizedObject),
                                       QStringLiteral("UnitTest"));
    }
    gtExternalizationManager->enableExternalization(true);

    auto extObj = std::make_unique<TestExternalizedObject>();
    extObj->setObjectName("TestObject");

    {
        auto data = extObj->fetchData();
        data.setValues(QVector<double>() << 1.0);
        data.setParams(QStringList() << "p1");
        ASSERT_TRUE(data.isValid());
    }

    ASSERT_TRUE(extObj->externalize());

    GtObjectMemento mem1 = extObj->toMemento();

    ASSERT_TRUE(extObj->internalize());
    EXPECT_EQ(extObj->internalValues(), QVector<double>() << 1.0);
    EXPECT_EQ(extObj->internalParams(), QStringList() << "p1");

    {
        auto data = extObj->fetchData();
        data.setValues(QVector<double>() << 2.0);
        ASSERT_TRUE(data.isValid());
    }

    GtObjectMemento mem2 = extObj->toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_FALSE(diff.isNull());
    EXPECT_EQ(diff.numberOfDiffSteps(), 1);
    ASSERT_EQ(diff.doc().elementsByTagName("object").size(), 1);

    // the diff must reflect the fetched left side: only the values list
    // changed
    EXPECT_EQ(countDiffElements(diff, "diff-propertylist-change", "values"), 1);
    EXPECT_EQ(countDiffElements(diff, "diff-property-change"), 0);
}

/// A changed member of a struct container entry must be reported as a
/// container entry change with exactly one nested scalar change.
TEST_F(TestGtObjectMementoDiff, containerEntryChange)
{
    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");
    GtObjectMemento mem1 = obj.toMemento();

    obj.environmentVars.at(0).setMemberVal("value", "/bin");
    GtObjectMemento mem2 = obj.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_FALSE(diff.isNull());
    ASSERT_EQ(diff.doc().elementsByTagName("object").size(), 1);

    const QDomNodeList changes =
        diff.doc().elementsByTagName("diff-property-container-entry-change");
    ASSERT_EQ(changes.size(), 1);
    for (int i = 0; i < changes.size(); ++i)
    {
        const QDomElement change = changes.at(i).toElement();
        EXPECT_EQ(change.attribute("name"), "environmentVars");
        EXPECT_FALSE(change.attribute("entryName").isEmpty());
    }
    EXPECT_EQ(countDiffElements(diff, "diff-property-container-entry-add"), 0);
    EXPECT_EQ(countDiffElements(diff, "diff-property-container-entry-remove"),
              0);

    // the changed member surfaces as a nested scalar change
    EXPECT_EQ(countDiffElements(diff, "diff-property-change", "value"), 1);
}

/// An added struct container entry must be reported as a container entry
/// add embedding the full entry, without any scalar change element.
TEST_F(TestGtObjectMementoDiff, containerEntryAdd)
{
    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");
    GtObjectMemento mem1 = obj.toMemento();

    obj.addEnvironmentVar("HOME", "/home/user");
    GtObjectMemento mem2 = obj.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_FALSE(diff.isNull());
    ASSERT_EQ(diff.doc().elementsByTagName("object").size(), 1);

    const QDomNodeList adds =
        diff.doc().elementsByTagName("diff-property-container-entry-add");
    ASSERT_EQ(adds.size(), 1);
    for (int i = 0; i < adds.size(); ++i)
    {
        const QDomElement add = adds.at(i).toElement();
        EXPECT_EQ(add.attribute("name"), "environmentVars");
        EXPECT_EQ(add.attribute("index"), "1");
    }
    EXPECT_EQ(countDiffElements(diff, "diff-property-container-entry-change"),
              0);
    EXPECT_EQ(countDiffElements(diff, "diff-property-container-entry-remove"),
              0);
    EXPECT_EQ(countDiffElements(diff, "diff-property-change"), 0);

    // the added entry is embedded into the add element
    bool found = false;
    const QDomNodeList props = diff.doc().elementsByTagName("property");
    for (int i = 0; i < props.size(); ++i)
    {
        const QDomElement prop = props.at(i).toElement();
        if (prop.attribute("name") == "value" && prop.text() == "/home/user")
        {
            found = true;
            break;
        }
    }
    EXPECT_TRUE(found);
}

/// A removed struct container entry must be reported as a container entry
/// remove embedding the full entry, without any scalar change element.
TEST_F(TestGtObjectMementoDiff, containerEntryRemove)
{
    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");
    obj.addEnvironmentVar("HOME", "/home/user");
    GtObjectMemento mem1 = obj.toMemento();

    obj.environmentVars.removeEntry(obj.environmentVars.begin());
    GtObjectMemento mem2 = obj.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_FALSE(diff.isNull());
    ASSERT_EQ(diff.doc().elementsByTagName("object").size(), 1);

    const QDomNodeList removes =
        diff.doc().elementsByTagName("diff-property-container-entry-remove");
    ASSERT_EQ(removes.size(), 1);
    for (int i = 0; i < removes.size(); ++i)
    {
        const QDomElement rem = removes.at(i).toElement();
        EXPECT_EQ(rem.attribute("name"), "environmentVars");
        EXPECT_EQ(rem.attribute("index"), "0");
    }
    EXPECT_EQ(countDiffElements(diff, "diff-property-container-entry-add"), 0);
    EXPECT_EQ(countDiffElements(diff, "diff-property-container-entry-change"),
              0);
    EXPECT_EQ(countDiffElements(diff, "diff-property-change"), 0);

    // the removed entry is embedded into the remove element
    bool found = false;
    const QDomNodeList props = diff.doc().elementsByTagName("property");
    for (int i = 0; i < props.size(); ++i)
    {
        const QDomElement prop = props.at(i).toElement();
        if (prop.attribute("name") == "value" && prop.text() == "/usr/bin")
        {
            found = true;
            break;
        }
    }
    EXPECT_TRUE(found);
}

/// A user metatype with QDataStream operators is stored with its streamed
/// value bytes: identical values must produce an empty diff with equal
/// hashes and a changed value must be detected exactly like the old
/// hash-based comparison did.
TEST_F(TestGtObjectMementoDiff, customStreamableMetatype)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Qt5 needs the stream operators registered explicitly to stream user
    // types across translation units (also avoids the QVariant::save assert
    // in debug builds)
    qRegisterMetaTypeStreamOperators<StreamableStruct>();
#endif

    obj1.setVariant(QVariant::fromValue(StreamableStruct{1, 1.5}));
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setVariant(QVariant::fromValue(StreamableStruct{1, 1.5}));
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    EXPECT_TRUE(diff.isNull());

    mem1.calculateHashes();
    mem2.calculateHashes();
    EXPECT_EQ(mem1.fullHash(), mem2.fullHash());

    // a changed value must be detected and reported as a property change
    obj1.setVariant(QVariant::fromValue(StreamableStruct{2, 2.5}));
    GtObjectMemento mem3 = obj1.toMemento();

    GtObjectMementoDiff diff2(mem1, mem3);
    ASSERT_FALSE(diff2.isNull());
    EXPECT_EQ(countDiffElements(diff2, "diff-property-change", "variantProp"),
              1);

    // the hash verdicts must agree with the byte verdicts
    mem1.calculateHashes();
    mem3.calculateHashes();
    EXPECT_NE(mem1.propertyHash(), mem3.propertyHash());
    EXPECT_NE(mem1.fullHash(), mem3.fullHash());
}

/// The variant hash treats a null and an empty QString as equal (it hashes
/// toString().toUtf8()): the diff must agree, while a changed text must
/// still be detected.
TEST_F(TestGtObjectMementoDiff, customQStringNullVsEmptyVariant)
{
    obj1.setVariant(QVariant(QString()));
    GtObjectMemento mem1 = obj1.toMemento();

    obj1.setVariant(QVariant(QString("")));
    GtObjectMemento mem2 = obj1.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    EXPECT_TRUE(diff.isNull());

    mem1.calculateHashes();
    mem2.calculateHashes();
    EXPECT_EQ(mem1.fullHash(), mem2.fullHash());

    // a changed text must still be detected
    obj1.setVariant(QVariant(QStringLiteral("changed")));
    GtObjectMemento mem3 = obj1.toMemento();

    GtObjectMementoDiff diff2(mem1, mem3);
    ASSERT_FALSE(diff2.isNull());
    EXPECT_EQ(countDiffElements(diff2, "diff-property-change", "variantProp"),
              1);
}

/// An unchanged struct container must produce no diff at all, matching the
/// equal full hashes of the old comparison.
TEST_F(TestGtObjectMementoDiff, containerUnchangedNoDiff)
{
    TestObject obj;
    obj.addEnvironmentVar("PATH", "/usr/bin");
    obj.addEnvironmentVar("HOME", "/home/user");
    GtObjectMemento mem1 = obj.toMemento();

    GtObjectMemento mem2 = obj.toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    EXPECT_TRUE(diff.isNull());

    mem1.calculateHashes();
    mem2.calculateHashes();
    EXPECT_EQ(mem1.fullHash(), mem2.fullHash());

    // sanity: the memento actually carries the container with both entries
    ASSERT_EQ(mem1.propertyContainers.size(), 1);
    EXPECT_EQ(mem1.propertyContainers.first().name, "environmentVars");
    EXPECT_EQ(mem1.propertyContainers.first().childProperties.size(), 2);
}

/// Two mementos of a fetched externalized object with identical data must
/// produce no diff without any fetch: both mementos already carry the full
/// data.
TEST_F(TestGtObjectMementoDiff, externalizedMementosFetchedIdenticalNoFetch)
{
    if (!gtObjectFactory->knownClass("TestExternalizedObject"))
    {
        gtObjectFactory->registerClass(GT_METADATA(TestExternalizedObject),
                                       QStringLiteral("UnitTest"));
    }
    gtExternalizationManager->enableExternalization(true);

    auto extObj = std::make_unique<TestExternalizedObject>();
    extObj->setObjectName("TestObject");

    {
        auto data = extObj->fetchData();
        data.setValues(QVector<double>() << 1.0);
        data.setParams(QStringList() << "p1");
        ASSERT_TRUE(data.isValid());
    }

    ASSERT_TRUE(extObj->externalize());

    // keep the data fetched: the mementos now carry the actual values
    ASSERT_TRUE(extObj->internalize());
    EXPECT_TRUE(extObj->isFetched());
    EXPECT_EQ(extObj->internalValues(), QVector<double>() << 1.0);

    GtObjectMemento mem1 = extObj->toMemento();
    GtObjectMemento mem2 = extObj->toMemento();

    GtObjectMementoDiff diff(mem1, mem2);
    EXPECT_TRUE(diff.isNull());

    mem1.calculateHashes();
    mem2.calculateHashes();
    EXPECT_EQ(mem1.fullHash(), mem2.fullHash());

    // the memento carries the fetched externalization info
    const auto info = mem1.externalizationInfo(*gtObjectFactory);
    EXPECT_TRUE(info.isExternalizedObject());
    EXPECT_TRUE(info.isFetched);
    EXPECT_EQ(info.hash, extObj->extHash());
}

/// Two fetched mementos of an externalized object whose in-memory data
/// differs must be diffed without any fetch: a re-fetch would reload the
/// old file contents and hide the change, so the reported values list
/// change proves the fetched state was used as-is.
TEST_F(TestGtObjectMementoDiff, externalizedMementosFetchedDifferentNoFetch)
{
    if (!gtObjectFactory->knownClass("TestExternalizedObject"))
    {
        gtObjectFactory->registerClass(GT_METADATA(TestExternalizedObject),
                                       QStringLiteral("UnitTest"));
    }
    gtExternalizationManager->enableExternalization(true);

    auto extObj = std::make_unique<TestExternalizedObject>();
    extObj->setObjectName("TestObject");

    {
        auto data = extObj->fetchData();
        data.setValues(QVector<double>() << 1.0);
        data.setParams(QStringList() << "p1");
        ASSERT_TRUE(data.isValid());
    }

    ASSERT_TRUE(extObj->externalize());

    ASSERT_TRUE(extObj->internalize());

    GtObjectMemento mem1 = extObj->toMemento();

    // modify the data in memory only: the externalized files (and thus the
    // cached hash) stay unchanged
    {
        auto data = extObj->fetchData();
        data.setValues(QVector<double>() << 2.0);
        ASSERT_TRUE(data.isValid());
    }

    GtObjectMemento mem2 = extObj->toMemento();

    // both mementos are fetched: the diff must work without any fetch
    GtObjectMementoDiff diff(mem1, mem2);
    ASSERT_FALSE(diff.isNull());
    EXPECT_EQ(diff.numberOfDiffSteps(), 1);
    ASSERT_EQ(diff.doc().elementsByTagName("object").size(), 1);

    EXPECT_EQ(countDiffElements(diff, "diff-propertylist-change", "values"), 1);
    EXPECT_EQ(countDiffElements(diff, "diff-property-change"), 0);

    // the object is still fetched after the diff
    EXPECT_TRUE(extObj->isFetched());
}
