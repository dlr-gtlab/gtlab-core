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

Built-in move actions
---------------------

The built-in **Processes** page provides a **Move** submenu in a process
component's context menu. Select one component and focus the process tree to
use the shortcuts listed below. These are the default bindings.

* **Move up** (Ctrl+Up) inserts the component before the previous visible
  sibling. **Move down** (Ctrl+Down) inserts it after the next visible
  sibling. Both actions use the current filter to find the neighboring row.
* **Move to parent** (Ctrl+Left) inserts the component immediately before
  its current parent in the grandparent task. Both ancestors must be tasks.
* **Move to next sub-task** (Ctrl+Right) inserts the component as the first
  child of the first task that follows it under the same parent. This action
  is available only for components whose current parent is a task. The search
  includes siblings hidden by the filter.

The component and any destination task must be ready. A move is unavailable
if either is a dummy or has a dummy ancestor. When a move changes the parent,
the destination task must also accept the component as a child.

Both entry points use ``GtProcessComponentModel::moveComponent()``, which
uses the same model path as drag and drop and emits the row-move signals
used for undo. When a move crosses root tasks, GTlab transfers property
connections whose endpoints move with the component, including stale
connections whose sole remaining endpoint moves. GTlab logs a warning and
removes connections that would span both root tasks.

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
