.. SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
..
.. SPDX-License-Identifier: MPL-2.0+

Workflow Blueprints
===================

The optional **Workflow Blueprints** module lets you reuse an existing task
with a small set of public inputs. With the module loaded, the Process Dock
offers a **Blueprints** page. Build the module from source by setting
``BUILD_WORKFLOW_BLUEPRINTS=ON`` in the GTlab CMake configuration.

Create a blueprint
------------------

1. Build and test a task in the normal Process Dock.
2. Open the task's context menu and choose **Create Blueprint…**.
3. Select the properties to expose. Set an input name, description and optional
   group in the interface editor.
4. Save the project. GTlab stores each definition as an individual
   ``.gtblueprint`` file in the project's ``blueprints/`` directory.

To rename a definition, select it on the Blueprints page and press **F2**,
or choose **Rename** from its context menu.

To reuse an optimization with another object, expose the workflow's object
link as an input. Use property connections to pass that link to other process
elements that need it.

Use and share a blueprint
-------------------------

Choose **From Blueprint** in the Process Dock's **Add** menu and select a
definition. The same choices are available on the **Select Task** page of
**New Task…**. You can also choose **Create Instance…** on the Blueprints page.
Set the public inputs and confirm.
The new **Blueprint Instance** appears as a single entry in the active task
group. Select it to edit its public inputs directly in the standard Properties
dock. Double-click the entry or choose **Configure Blueprint Inputs…** to open
all its public inputs in a dialog. You can queue
and run the instance in the usual way. **Inspect Blueprint Workflow…** opens a
read-only view of the underlying workflow. Definition edits apply to future
instances.

Use **Export Blueprint…** to share an individual file, then
**Import Blueprint…** to add it to another project. In the target project,
select the project objects the new instance should use. The modules that
provide the task and calculator types must be installed.

To change the workflow itself, choose **Create Editable Task…** on the
Blueprints page. Edit and test that task, then create a new blueprint from it.
