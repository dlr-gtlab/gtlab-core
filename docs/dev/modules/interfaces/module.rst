.. _moduleinterface:

Module interface
================

:cpp:class:`GtModuleInterface` is the entry point GTlab requires from every
module. The entry-point class is a ``QObject`` and uses ``GT_MODULE()`` to add
the Qt plugin metadata and module identity.

.. code-block:: cpp

  #include <QObject>

  #include "gt_moduleinterface.h"
  #include "gt_versionnumber.h"

  class MyModule : public QObject, public GtModuleInterface
  {
      Q_OBJECT
      GT_MODULE()

  public:
      GtVersionNumber version() override;
      QString description() const override;
  };

``GT_MODULE()`` implements :cpp:func:`GtModuleInterface::ident` using the
``GT_MODULE_ID`` compile definition set by ``add_gtlab_module``. Module code
therefore does not implement ``ident()`` itself. The macro can optionally name
a Qt plugin metadata file, for example ``GT_MODULE("mymodule.json")``.

Identity, version, and description
----------------------------------

The module ID is configured once in CMake:

.. code-block:: cmake

  add_gtlab_module(MyModule
    MODULE_ID "My Module"
    SOURCES src/mymodule.cpp src/mymodule.h
  )

Keep this ID stable after releasing the module. GTlab uses it for plugin
identity, settings, logs, metadata locations, and stored module information.
Use semantic versioning for the module version so users can see at a glance
whether a release is backward compatible or requires attention during an
update.

Return a three-part module version and a short, user-facing description:

.. code-block:: cpp

  GtVersionNumber MyModule::version()
  {
      return {1, 2, 0};
  }

  QString MyModule::description() const
  {
      return QStringLiteral("Creates and evaluates example engine models.");
  }

Increment the version whenever distributing changed module binaries. If a
release changes persisted project data, provide explicit upgrade routines so
older projects can be migrated.

User-visible metadata
---------------------

Override ``metaInformation()`` to show author, contact, and short license
information in GTlab's module details. ``add_gtlab_module`` can also install
optional files that make the module easier to understand for users:

.. list-table:: Optional module metadata
   :header-rows: 1

   * - Argument
     - Purpose
   * - ``README_FILE``
     - Copies a README into ``<module-dir>/meta/<MODULE_ID>/`` so users can
       read a short module overview inside GTlab.
   * - ``CHANGELOG_FILE``
     - Copies a changelog into ``<module-dir>/meta/<MODULE_ID>/`` so users can
       see what changed between releases.
   * - ``EXAMPLES_DIR``
     - Installs bundled example content under ``<install-prefix>/examples/``
       so GTlab can show example projects together with the module.

.. code-block:: cmake

  add_gtlab_module(MyModule
    MODULE_ID "My Module"
    README_FILE "${PROJECT_SOURCE_DIR}/README.md"
    CHANGELOG_FILE "${PROJECT_SOURCE_DIR}/CHANGELOG.md"
    EXAMPLES_DIR "${PROJECT_SOURCE_DIR}/examples/"
    SOURCES src/mymodule.cpp src/mymodule.h
  )

These files help users identify the installed module and understand changes
without requiring access to its source repository. ``EXAMPLES_DIR`` is useful
when the module should ship tutorial material or starter projects alongside
the runtime plugin.

If you do not use CMake installation, copy the files to the same locations
manually:

* README and changelog into ``<module-dir>/meta/<MODULE_ID>/``
* example folders into ``<install-prefix>/examples/``

Example folders under ``EXAMPLES_DIR`` should follow the structure expected by
GTlab:

.. code-block:: text

  EXAMPLE_DIR/
    ├── project/
    │   └── <GTlab project content>
    ├── index.json
    └── picture.png

Loading hooks
-------------

The interface provides two optional startup hooks:

``onLoad()``
  Called immediately after GTlab has accepted and registered the plugin. Use
  it only for work that must happen during module loading.

.. _moduleinterface-init-hook:

``init()``
  Called later while the application starts. Use it for module initialization
  that depends on GTlab services, such as registering module settings.

Keep both hooks lightweight and deterministic. Avoid creating feature widgets
or opening projects during startup; registered factories and metadata allow
GTlab to create feature objects when users request them.

Module-wide optional features
-----------------------------

:cpp:class:`GtModuleInterface` also offers default-empty registration methods
for cross-module shared functions, batch command-line functions, and project
data upgrade routines. Override only the feature you provide:

* ``sharedFunctions()`` exposes functions without a compile-time dependency
  between modules; see :doc:`../shared_functions`;
* ``commandLineFunctions()`` adds commands to the GTlab batch application; and
* ``upgradeRoutines()`` migrates persisted module data to newer versions.

For a complete minimal project, continue with :ref:`create-basic-module`.

Project State IO
----------------

Project State is the internal, persistable state of a GTlab project. Project
State Files represent it on disk, for example as package files, tasks, or a
Blueprint catalog. Modules can add Project State independently of packages by
registering a loader and saver together in ``init()``:

.. code-block:: cpp

  #include "gt_projectstateio.h"

  const bool registered = gt::registerProjectStateIO(
      ident(), {QStringLiteral("blueprints"), loadBlueprints, saveBlueprints});

Handle a false return as an initialization error. Each registration owns its
entire direct subdirectory of the project. A module can register more than one
directory using distinct names. Use lowercase ASCII letters, digits, hyphens
and underscores. Managed Project Files, such as STEP
files, scripts, meshes, and simulation results, are independent project
artifacts and have a separate lifecycle. Unmanaged Files have no GTlab
registration.

Use the supplied ``QDir`` for all Project State IO. GTlab considers each registered
loader when opening a project, even if the directory does not exist. The loader
can return an empty result or initialize a parentless root object. GTlab moves
the object to the project thread and attaches it. Callbacks run synchronously
and may run on an IO worker. Keep the project read-only, avoid GUI calls, and
keep the callbacks valid for as long as GTlab may call them.

Return a non-empty error to report a load failure. The project still opens and
reports the problem in its irregularities. GTlab skips the corresponding saver
until the project is reopened. A saver that returns false or throws stops the
save. Files already written stay on disk. Create the target directory only
when writing state.

The project manifest records each saved state directory and its owning module.
A saver that leaves no directory does not add a declaration.
Save As saves the cloned state through the registered saver, or copies the
saved directory when a module is unavailable or its loader failed. Backup
restore replaces declared Project State Directories as units and preserves
unrelated files.
