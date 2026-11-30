# SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
#
# SPDX-License-Identifier: MPL-2.0+

add_library(GTlabWorkflowBlueprintModel STATIC
    gt_workflowblueprint.h
    gt_workflowblueprint.cpp
    gt_blueprintcatalog.h
    gt_blueprintcatalog.cpp
    gt_blueprinttask.h
    gt_blueprinttask.cpp
)
set_target_properties(GTlabWorkflowBlueprintModel PROPERTIES
    AUTOMOC ON
    POSITION_INDEPENDENT_CODE ON
)
target_include_directories(GTlabWorkflowBlueprintModel PUBLIC .)
target_compile_definitions(GTlabWorkflowBlueprintModel PRIVATE "GT_MODULE_ID=\"Workflow Blueprints\"")
target_link_libraries(GTlabWorkflowBlueprintModel PUBLIC GTlab::Core)

add_gtlab_module(WorkflowBlueprints MODULE_ID "Workflow Blueprints"
    SOURCES
        gt_workflowblueprintmodule.cpp
        gt_blueprintdescription.h
        gt_blueprintdialogs.h
        gt_blueprintdialogs.cpp
        gt_blueprinticons.h
        gt_blueprinticons.cpp
        gt_blueprintpage.h
        gt_blueprintpage.cpp
)
target_link_libraries(WorkflowBlueprints PRIVATE GTlab::Gui GTlabWorkflowBlueprintModel)
