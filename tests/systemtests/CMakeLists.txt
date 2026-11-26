# SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
#
# SPDX-License-Identifier: MPL-2.0+

find_package(Python3 COMPONENTS Interpreter QUIET)

if (NOT Python3_Interpreter_FOUND)
    message(WARNING "Pytest system tests are disabled: Python 3 was not found.")
else()
    execute_process(
        COMMAND ${Python3_EXECUTABLE} -c "import pytest"
        RESULT_VARIABLE PYTEST_IMPORT_RESULT
        OUTPUT_QUIET
        ERROR_QUIET
    )

    if (PYTEST_IMPORT_RESULT EQUAL 0)
        add_test(
            NAME SystemTest.RunTaskFromMemento
            COMMAND ${Python3_EXECUTABLE} -m pytest
                    ${CMAKE_CURRENT_SOURCE_DIR}/run_task_from_memento/test_run_task_from_memento.py
        )

        add_test(
            NAME SystemTest.RunOperationFromMemento
            COMMAND ${Python3_EXECUTABLE} -m pytest
                    ${CMAKE_CURRENT_SOURCE_DIR}/run_operation_from_memento/test_run_operation_from_memento.py
        )

        add_test(
            NAME SystemTest.RunPropertyOverrides
            COMMAND ${Python3_EXECUTABLE} -m pytest
                    ${CMAKE_CURRENT_SOURCE_DIR}/run_property_overrides/test_run_property_overrides.py
        )

        set_tests_properties(SystemTest.RunTaskFromMemento PROPERTIES
            ENVIRONMENT "GTLAB_CONSOLE=$<TARGET_FILE:GTlabConsole>;QT_QPA_PLATFORM=offscreen"
            LABELS "SystemTest;Batch"
        )

        set_tests_properties(SystemTest.RunOperationFromMemento PROPERTIES
            ENVIRONMENT "GTLAB_CONSOLE=$<TARGET_FILE:GTlabConsole>;QT_QPA_PLATFORM=offscreen"
            LABELS "SystemTest;Batch"
        )

        set_tests_properties(SystemTest.RunPropertyOverrides PROPERTIES
            ENVIRONMENT "GTLAB_CONSOLE=$<TARGET_FILE:GTlabConsole>;QT_QPA_PLATFORM=offscreen"
            LABELS "SystemTest;Batch"
        )

        add_test(
            NAME SystemTest.ImportToSession
            COMMAND ${Python3_EXECUTABLE} -m pytest
                    ${CMAKE_CURRENT_SOURCE_DIR}/import_to_session/test_import_to_session.py
        )

        set_tests_properties(SystemTest.ImportToSession PROPERTIES
            ENVIRONMENT "GTLAB_CONSOLE=$<TARGET_FILE:GTlabConsole>;QT_QPA_PLATFORM=offscreen"
            LABELS "SystemTest;Batch"
        )

        add_test(
            NAME SystemTest.ModuleAbiCompatibility
            COMMAND ${Python3_EXECUTABLE} -m pytest
                    ${CMAKE_CURRENT_SOURCE_DIR}/module_abi/test_module_abi.py
        )

        set(GTLAB_MODULE_ABI_TEST_ENVIRONMENT
            "GTLAB_CONSOLE=$<TARGET_FILE:GTlabConsole>"
            "GTLAB_ABI_TEST_MODULE=$<TARGET_FILE:AbiTestModule>"
            "GTLAB_ABI_TEST_ADJACENT_LIBRARY=$<TARGET_FILE:AbiAdjacentDependency>"
            "GTLAB_ABI_TEST_INCOMPATIBLE_MODULE=$<TARGET_FILE:AbiTestModuleIncompatible>"
            "GTLAB_ABI_TEST_MISSING_MODULE=$<TARGET_FILE:AbiTestModuleMissing>"
            "GTLAB_ABI_METADATA_INSPECTOR=$<TARGET_FILE:ModuleMetadataInspector>"
            "GTLAB_CORE_VERSION=${GTLAB_CORE_VERSION}"
            "GTLAB_MODULE_ABI=${GTLAB_MODULE_ABI}"
            "QT_QPA_PLATFORM=offscreen"
        )
        set_tests_properties(SystemTest.ModuleAbiCompatibility PROPERTIES
            ENVIRONMENT "${GTLAB_MODULE_ABI_TEST_ENVIRONMENT}"
            LABELS "SystemTest;Batch;Modules"
        )

        if (TARGET WorkflowBlueprints)
            add_test(
                NAME SystemTest.WorkflowBlueprintsModule
                COMMAND ${Python3_EXECUTABLE} -m pytest
                        ${CMAKE_CURRENT_SOURCE_DIR}/workflow_blueprints/test_workflow_blueprints.py
            )
            set_tests_properties(SystemTest.WorkflowBlueprintsModule PROPERTIES
                ENVIRONMENT "GTLAB_CONSOLE=$<TARGET_FILE:GTlabConsole>;GTLAB_BLUEPRINT_MODULE=$<TARGET_FILE:WorkflowBlueprints>;QT_QPA_PLATFORM=offscreen"
                LABELS "SystemTest;Batch;Modules"
            )
        endif()

        set(GTLAB_SYSTEMTESTS_ENABLED TRUE PARENT_SCOPE)
    else()
        message(WARNING
            "Pytest system tests are disabled: install dependencies from "
            "${CMAKE_CURRENT_SOURCE_DIR}/requirements.txt."
        )
    endif()
endif()

add_custom_target(systemtests
    DEPENDS
        GTlabConsole
        AbiTestModule
        AbiTestModuleIncompatible
        AbiTestModuleMissing
        ModuleMetadataInspector
        TestDatamodelInterface
        TestMdiInterface
        TestProcessInterface
)
if (TARGET WorkflowBlueprints)
    add_dependencies(systemtests WorkflowBlueprints)
endif()
