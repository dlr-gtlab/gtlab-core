# SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
#
# SPDX-License-Identifier: MPL-2.0+

#             ______________      __
#            / ____/_  __/ /___  / /_
#           / / __  / / / / __ `/ __
#          / /_/ / / / / / /_/ / /_/ /
#         ____/ /_/ /_/\__,_/_.___/

set(headers
    batchremote.h
    gt_consoleparser.h
    gt_consolepropertyoverrides.h
    gt_remoteprocessrunner.h
    gt_remoteprocessrunnerstates.h
    gt_consolerunprocess.h
    gt_consolerunoperationfrommemento.h
    gt_consoleruntaskfrommemento.h
    gt_consoleupgradeproject.h
)

set(sources
    batch.cpp
    batchremote.cpp
    gt_consoleparser.cpp
    gt_consolepropertyoverrides.cpp
    gt_remoteprocessrunner.cpp
    gt_remoteprocessrunnerstates.cpp
    gt_consolerunprocess.cpp
    gt_consolerunoperationfrommemento.cpp
    gt_consoleruntaskfrommemento.cpp
    gt_consoleupgradeproject.cpp
)

if (WIN32)
    set(sources ${sources} batch.rc)
    set_source_files_properties(batch.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/icon.ico"
    )
endif(WIN32)



add_executable(GTlabConsole  ${sources} ${headers})
target_compile_definitions(GTlabConsole
    PRIVATE GT_MODULE_ID="Batch" GT_EXEC_ID="Exec"
)

target_link_libraries(GTlabConsole
    PRIVATE
    GTlabCore
    GTlabDataProcessor
    GTlabGui
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Xml
)

gtlab_set_install_rpath(GTlabConsole
    RELEASE_DIR "${GTLAB_INSTALL_RUNTIME_DIR_RELEASE}"
    DEBUG_DIR "${GTLAB_INSTALL_RUNTIME_DIR_DEBUG}")
install(TARGETS GTlabConsole DESTINATION "${GTLAB_INSTALL_RUNTIME_DIR}")

######################################################################
