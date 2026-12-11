Extending the Process Dock
==========================

Modules can add process-specific pages and actions to the Process Dock.
Register these contributions from the ``init()`` hook of
:ref:`GtModuleInterface <moduleinterface>`. See the :ref:`init() hook
documentation <moduleinterface-init-hook>` for when GTlab calls it. The
Process Dock calls page factories after module initialization, when it is
ready to create its pages.

Add a page
----------

Derive a page from :cpp:class:`GtProcessDockPage`, return a stable unique ID
and a non-empty title, then register a factory:

.. code-block:: cpp

  #include "gt_processdockextensions.h"

  class ResultsPage : public GtProcessDockPage
  {
  public:
      QString pageId() const override
      {
          return QStringLiteral("my-module-results");
      }

      QString title() const override
      {
          return tr("Results");
      }

      // Build the page's widgets in this constructor.
  };

  void MyModule::init()
  {
      gt::gui::registerProcessDockPage(
          this, [] { return new ResultsPage; });
  }

The Process Dock owns each page returned by a factory. Contributed pages
appear as tabs alongside **Processes**, and ``icon()`` supplies the optional
tab icon. The tab bar only appears when at least one module contributes a
valid page. Emit ``activationRequested()`` to select the page and bring the
Process Dock to the front, for example after the user invokes a related
command. GTlab ignores null pages, pages with an empty or duplicate ID, and
pages with an empty title. The built-in ``processes`` page ID is reserved.

Add actions
-----------

An Add action receives the selected task as its target. If no task is selected,
it receives the current task group. Register it from ``MyModule::init()`` and
pass the module interface as the owner so invokable callbacks use the module
object as their parent.

Built-in move actions
----------------------

The built-in **Processes** page adds a *Move element* group to a process
component's context menu with the entries **Move 1 up**, **Move 1 down**,
**Move to parent**, and **Move to next sub-task**. These re-arrange elements
without relying on drag and drop.

* **Move 1 up** / **Move 1 down** re-order the component within its current
  hierarchy level. They are only enabled when a visible sibling exists above or
  below.
* **Move to parent** moves a sub-task before its current parent in the higher
  task. It is only enabled for a sub-task whose parent is not a root task.
* **Move to next sub-task** moves a calculator into the next available child
  task of its current parent. It is only enabled for a calculator whose parent
  has a child task.

Moving a component to a new root task transfers the property connections that
refer only to components inside the moved subtree and drops the connections
that would be lost, mirroring the drag and drop behavior.

Add actions
-----------

An action in a process component's context menu receives the clicked process
component. Register it from the same ``MyModule::init()`` hook.

The module interface owns both registrations. GTlab ignores them after the
owner is destroyed. Use the ``GtObjectUIAction`` visibility and verification
methods to hide or disable actions for targets that do not support them. See
:cpp:class:`GtObjectUIAction` for the available callback options.

Register both actions from ``MyModule::init()``:

.. code-block:: cpp

  void MyModule::init()
  {
      gt::gui::registerProcessAddAction(
          this,
          GtObjectUIAction(QStringLiteral("Add result"),
                           GtObjectUIAction::InvokableActionMethod(
                               [this](QObject*, GtObject* target) {
                                   // Add an object to target.
                               })));

      gt::gui::registerProcessContextAction(
          this,
          GtObjectUIAction(QStringLiteral("Inspect process"),
                           GtObjectUIAction::InvokableActionMethod(
                               [this](QObject*, GtObject* component) {
                                   // Inspect the clicked process component.
                               })));
  }

Manual smoke test
-----------------

The ``TestMdiInterface`` test module registers a sample page and both action
types from ``init()``. Check the following with and without the module:

* Start GTlab without any modules that contribute Process Dock pages and
  confirm that the process view appears without a tab bar.
* Load the test module, switch between the **Processes** and **Test MDI
  Interface** tabs, and check that each displays its own page.
* Select task A, right-click task B, open **Add...**, and trigger **Show Add
  Target**. The page should report task B. The built-in **New Task...**,
  **New Calculator...**, and last-used entries should also use task B as their
  insertion parent.
* Clear the task selection, trigger **Show Add Target** from **Add...**, and
  confirm that the page reports the current task group.
* In **Processes**, open a process component's context menu and trigger
  **Show Context Target**. The dock should switch to **Test MDI Interface**
  and report the clicked component.
