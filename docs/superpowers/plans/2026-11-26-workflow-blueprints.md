<!--
SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)

SPDX-License-Identifier: MPL-2.0+
-->

# Workflow Blueprints Implementation Plan

> Execute in the existing Worktrunk worktree. Keep each step independently verifiable.

**Goal**. Turn an existing GTlab task into a portable project-local blueprint and create both configured instances and editable tasks from it.

**Architecture**. An optional module contributes its UI through the Process Dock registry. A small Core project-file extension attaches undoable module state and participates in normal project I/O, including backup. Each definition has its own file and uses the existing task memento and UUID remapping.

**Tech stack**. C++, Qt Widgets, CMake, Worktrunk and existing GTlab tests.

**Spec**. [Workflow Blueprints design](../specs/2026-11-26-workflow-blueprints-design.md)

## Global constraints

- Base the branch on PR #1619 and integrate the copy changes from #1536.
- Preserve task types and module-interface ABI. Register UI contributions through the public extension points.
- Store each definition as `blueprints/<uuid>.gtblueprint`. Use project save, discard and backup semantics.
- Keep test additions inside the existing `GTlabUnitTest` runner. Use existing fixtures and exercise the built module through the normal application.
- Use the isolated Worktrunk build directory for every build and test.

## Review focus

- A task with duplicate names and a nested relative link must address the copied elements.
- A portable object binding propagated through a property connection must count as one public input.
- A project can discard unsaved definition changes or restore an older backup with fewer definition files.
- An invalid or unknown definition must survive normal saving. A failed extension save must be reported.
- An instance uses its own input metadata after changes to the originating definition.

## Tasks

### 1. Integrate copying and establish the baseline

- [x] Merge #1536 into the feature branch. Resolve competing Process Dock code in favor of both the extension actions and UUID-based paste.
- [x] Configure with `BUILD_UNITTESTS=ON` and `BUILD_TESTMODULES=ON` in the existing `build/` directory.
- [x] Build `GTlab`, `GTlabUnitTest` and `GTlabProcessDockUnitTest`. Run the existing task-copy and Process Dock tests.

### 2. Add generic project file contributions

- [x] Add `gt_projectfileextension.h/.cpp` to Core. Register a single directory name and load/save callbacks per contributor. Connect to `GtLoadProjectHelper` and `GtProject`.
- [x] Persist managed directories in project metadata and use the union of the current and backup metadata at restore. Restrict declarations to single valid directory names.
- [x] Reuse existing project tests for load/save roundtrip, failure propagation and restoring a directory with fewer files.

### 3. Implement blueprint data and workflow operations

- [x] Define the blueprint document, stable input and revision IDs, and instance provenance under `src/workflow_blueprints/`.
- [x] Implement storing and importing one file per definition, preserving unreadable files, and exchanging portable copies. Use `QSaveFile` and validate imported classes and property references against the task memento.
- [x] Restore and copy through the task factory, UUID map and #1536 helpers. Build a prepared task and resolved input list before any model insertion.
- [x] Add focused cases to `GTlabUnitTest` for persistence, portable import, linked inputs and two independent custom-task instances.

### 4. Connect the optional Qt module

- [x] Build the separate module behind `BUILD_WORKFLOW_BLUEPRINTS`. Add process context actions, Add action and Blueprint page through PR #1619.
- [x] Use a generic property-editor adapter backed by the existing property items. Pass the project as the object-link lookup scope and edit a staged task.
- [x] Implement authoring, interface changes, import/export, instance creation and configuration, and creation of an editable task. Put accepted mutations in the existing undo path.
- [x] Document the module and verify that it loads and shuts down through the existing Python system-test setup.
- [x] Present each instance as one leaf with its own Properties view, public-input configuration and read-only workflow inspection. Reuse the existing Process Dock test executable to verify that managed and ordinary tasks are presented differently.

### 5. Verify and review

- [x] Run the focused tests, existing unit suite and the Process Dock suite.
- [ ] Complete the interactive smoke test. GTlab opened the test project with the module installed. Computer Use was stopped before the workflow steps.
- [x] Review the feature against the approved design and check the diff.
