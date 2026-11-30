.. SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
..
.. SPDX-License-Identifier: MPL-2.0+

Workflow Blueprints
===================

The optional **Workflow Blueprints** module lets you reuse an existing task
with a small set of public inputs. With the module loaded, the Process Dock
offers a **Blueprints** tab. Build the module from source by setting
``BUILD_WORKFLOW_BLUEPRINTS=ON`` in the GTlab CMake configuration.

Create a blueprint
------------------

1. Build and test a task in the normal Process Dock.
2. Open the task's context menu and choose **Create Blueprint…**.
3. In **Description**, use **Write** to explain what the workflow does in
   Markdown and **Preview** to check how it reads. In **Inputs**, check the
   properties to expose and give each one a public name, description and
   optional group. Enter a category such as ``Aerodynamics / Compressors``
   to group related blueprints. Inputs use property types that can be
   restored dynamically, including text, Boolean, integer, double and object
   links.
4. Save the project. GTlab stores each definition as an individual
   ``.gtblueprint`` file in the project's ``blueprints/`` directory.

Use **Icon → Choose…** in the blueprint editor to search and select a built-in
GTlab icon. The selected icon is saved with the blueprint and appears in the
catalog and details. Choose **Use Default** to restore the blueprint icon.

To rename a blueprint or category, select it on the Blueprints tab and press
**F2**, or choose **Rename** from its context menu. A category rename applies
to its subcategories as well. Drag a blueprint onto a category to move it.
Drop it onto **Uncategorized** to remove its category assignment.

To reuse an optimization with another object, expose the workflow's object
link as an input. Use property connections to pass that link to other process
elements that need it.

Use and share a blueprint
-------------------------

Open the **Blueprints** tab to browse the categories or search by name,
category or description. Select a blueprint to read its description and see
its public inputs, including their types or units. Drag the divider to adjust
how much room the catalog and the details have. Choose **Create Instance…**
at the bottom to use the selected blueprint.

You can also choose **From Blueprint** in the Process Dock's **Add** menu or
pick a blueprint from the **Blueprints** category under **New Task…**.
Set the public inputs in the property table and confirm.
The new **Blueprint Task** appears in the active task group. Select it to edit
its public inputs directly in the standard Properties dock or choose
**Configure Blueprint Inputs…** to edit them in a dialog. The task stores a
snapshot of the workflow and restores it when it runs. It also keeps the
blueprint icon that was selected when the instance was created. Use
**Inspect Blueprint Workflow…** to view the stored workflow. Definition edits
apply to future instances. Running an instance requires the Workflow
Blueprints module and the modules used by its stored workflow.

In the **⋯** menu, use **Export Blueprint…** to share an individual file, then
**Import Blueprint…** to add it to another project. In the target project,
select the project objects the new instance should use. The modules that
provide the task and calculator types must be installed.

To change the workflow itself, choose **⋯ → Create Editable Task…** on the
Blueprints tab. Edit and test that task, then create a new blueprint from it.
