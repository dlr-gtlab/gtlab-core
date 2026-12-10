# SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
#
# SPDX-License-Identifier: MPL-2.0+

#             ______________      __
#            / ____/_  __/ /___  / /_
#           / / __  / / / / __ `/ __
#          / /_/ / / / / / /_/ / /_/ /
#         ____/ /_/ /_/\__,_/_.___/


set(headers
    gt_commandlinefunction.h
    gt_commandlineparser.h
    gt_filesystem.h
    gt_logmodel.h
    gt_functionalinterface.h
    gt_processexecutormanager.h
    gt_propertyconnectionfunctions.h
    gt_sharedfunction.h
    network/gt_accessdata.h
    network/gt_accessmanager.h
    network/gt_accessgroup.h
    network/gt_hostinfo.h
    network/gt_networkinterface.h
    network/gt_accessdataconnection.h
    network/gt_abstractaccessdataconnection.h
    network/gt_accessselectionproperty.h
    network/gt_downloaditem.h
    network/gt_downloader.h
    network/gt_tcpsocket.h
    process_management/gt_processfactory.h
    process_management/gt_task.h
    process_management/gt_calculator.h
    process_management/gt_processdata.h
    process_management/gt_processinterface.h
    process_management/gt_processmoduleloader.h
    process_management/gt_calculatorfactory.h
    process_management/gt_taskfactory.h
    process_management/gt_taskgroup.h
    process_management/gt_tasklink.h
    process_management/gt_abstractrunnable.h
    process_management/gt_processcomponent.h
    process_management/gt_abstractcalculatorexecutor.h
    process_management/gt_calculatorexecinterface.h
    process_management/gt_calculatorexecutorlist.h
    process_management/gt_calculatorprovider.h
    process_management/gt_taskprovider.h
    process_management/gt_abstractprocessprovider.h
    process_management/gt_abstractprocessdata.h
    process_management/gt_calculatordata.h
    process_management/gt_taskrunner.h
    process_management/gt_loop.h
    process_management/gt_doublemonitoringproperty.h
    process_management/gt_intmonitoringproperty.h
    process_management/gt_monitoringdata.h
    process_management/gt_monitoringdatatable.h
    process_management/gt_monitoringdataset.h
    process_management/gt_environment.h
    process_management/gt_taskdata.h
    process_management/gt_residualloop.h
    process_management/gt_parameterloop.h
    process_management/gt_calculatorhelperfactory.h
    process_management/gt_stringmonitoringproperty.h
    process_management/process_runner/commands/gt_processrunnercommand.h
    process_management/process_runner/commands/gt_processrunnernotification.h
    process_management/process_runner/commands/gt_processrunnerresponse.h
    process_management/process_runner/gt_processrunneraccessdataconnection.h
    process_management/process_runner/gt_processrunnercommandfactory.h
    process_management/process_runner/gt_processrunnerconnectionstrategy.h
    process_management/process_runner/gt_processrunnerglobals.h
    process_management/process_runner/gt_processrunnertcpconnection.h
    process_management/calculators/gt_exporttomementocalculator.h
    process_management/helper/gt_cleanuppropertyconnections.h
    process_management/helper/gt_deepcopytask.h
    process_management/helper/gt_taskanalysis.h
    process_management/helper/gt_pasteprocesselement.h
    process_management/helper/gt_movepropertyconnectionstonewroot.h
    settings/gt_shortcutsettingsdata.h
    collection/gt_collectionsinstallpath.h
    states/gt_state.h
    states/gt_stategroup.h
    states/gt_statehandler.h
    states/gt_statecontainer.h
    gt_coreapplication.h
    gt_applicationpaths.h
    gt_executioncontext.h
    gt_executionenvironment.h
    gt_executionresult.h
    operations/gt_executionevent.h
    operations/gt_executioneventstream.h
    operations/gt_executioneventfilewriter.h
    operations/gt_executableoperation.h
    operations/gt_operationapplystatus.h
    operations/gt_operationexecutioncontext.h
    operations/gt_operationexecutionresult.h
    operations/gt_operationinterface.h
    operations/gt_stdioexecutioneventencoder.h
    gt_projectexecutionguard.h
    gt_core_exports.h
    gt_footprint.h
    gt_globals.h
    gt_projectanalyzer.h
    gt_projectdependencyanalyzer.h
    gt_saveprojecthelper.h
    gt_session.h
    gt_project.h
    gt_projectstateio.h
    gt_projectsettings.h 
    settings/gt_settingsitem.h
    settings/gt_abstractsettings.h
    settings/gt_settings.h
    gt_coreprocessexecutor.h
    gt_explorermodel.h
    provider/gt_projectprovider.h
    gt_treefiltermodel.h
    gt_checkablestringlistmodel.h
    gt_coremoduleloader.h
    gt_runnable.h
    gt_objectfiltermodel.h
    gt_projectdiffpatch.h
    gt_coredatamodel.h
    gt_loadprojecthelper.h
    gt_updatechecker.h
    gt_abstractloadinghelper.h
    gt_moduleinterface.h
    gt_moduleloader.h
    gt_modules.h
    gt_datamodelinterface.h
    gt_command.h
    gt_moduleupgradeutilities.h
)

set(hdr_private
  collection/gt_migratecollectionsdata.h
  internal/gt_coreapplication_p.h
  internal/gt_filesystem_p.h
  internal/gt_moduleupgrader.h
  internal/gt_projectstateio_p.h
  internal/gt_projectlayout.h
  internal/gt_modulemetadata.h
  internal/gt_commandlinefunctionhandler.h
  internal/gt_coreupgraderoutines.h
  internal/gt_legacyprojectaccess.h
  internal/gt_platformspecifics.h
  internal/gt_projectio.h
  internal/gt_sharedfunctionhandler.h
)

set(sources
    gt_commandlinefunction.cpp
    gt_commandlineparser.cpp
    gt_filesystem.cpp
    gt_logmodel.cpp
    gt_processexecutormanager.cpp
    gt_propertyconnectionfunctions.cpp
    gt_sharedfunction.cpp
    collection/gt_collectionsinstallpath.cpp
    collection/gt_migratecollectionsdata.cpp
    internal/gt_commandlinefunctionhandler.cpp
    internal/gt_coreupgraderoutines.cpp
    internal/gt_legacyprojectaccess.cpp
    internal/gt_platformspecifics.cpp
    internal/gt_projectio.cpp
    internal/gt_sharedfunctionhandler.cpp
    network/gt_accessdata.cpp
    network/gt_accessmanager.cpp
    network/gt_accessgroup.cpp
    network/gt_accessdataconnection.cpp
    network/gt_abstractaccessdataconnection.cpp
    network/gt_accessselectionproperty.cpp
    network/gt_downloaditem.cpp
    network/gt_downloader.cpp
    network/gt_hostinfo.cpp
    network/gt_tcpsocket.cpp
    process_management/gt_processfactory.cpp
    process_management/gt_task.cpp
    process_management/gt_calculator.cpp
    process_management/gt_processdata.cpp
    process_management/gt_processmoduleloader.cpp
    process_management/gt_calculatorfactory.cpp
    process_management/gt_taskfactory.cpp
    process_management/gt_taskgroup.cpp
    process_management/gt_tasklink.cpp
    process_management/gt_abstractrunnable.cpp
    process_management/gt_processcomponent.cpp
    process_management/gt_abstractcalculatorexecutor.cpp
    process_management/gt_calculatorexecutorlist.cpp
    process_management/gt_calculatorprovider.cpp
    process_management/gt_taskprovider.cpp
    process_management/gt_abstractprocessprovider.cpp
    process_management/gt_abstractprocessdata.cpp
    process_management/gt_calculatordata.cpp
    process_management/gt_taskrunner.cpp
    process_management/gt_loop.cpp
    process_management/gt_doublemonitoringproperty.cpp
    process_management/gt_intmonitoringproperty.cpp
    process_management/gt_monitoringdata.cpp
    process_management/gt_monitoringdatatable.cpp
    process_management/gt_monitoringdataset.cpp
    process_management/gt_environment.cpp
    process_management/gt_taskdata.cpp
    process_management/gt_residualloop.cpp
    process_management/gt_parameterloop.cpp
    process_management/gt_calculatorhelperfactory.cpp
    process_management/gt_stringmonitoringproperty.cpp
    process_management/process_runner/commands/gt_processrunnercommand.cpp
    process_management/process_runner/commands/gt_processrunnernotification.cpp
    process_management/process_runner/commands/gt_processrunnerresponse.cpp
    process_management/process_runner/gt_processrunneraccessdataconnection.cpp
    process_management/process_runner/gt_processrunnercommandfactory.cpp
    process_management/process_runner/gt_processrunnerconnectionstrategy.cpp
    process_management/process_runner/gt_processrunnerglobals.cpp
    process_management/process_runner/gt_processrunnertcpconnection.cpp
    process_management/calculators/gt_exporttomementocalculator.cpp
    process_management/helper/gt_cleanuppropertyconnections.cpp
    process_management/helper/gt_deepcopytask.cpp
    process_management/helper/gt_taskanalysis.cpp
    process_management/helper/gt_pasteprocesselement.cpp
    process_management/helper/gt_movepropertyconnectionstonewroot.cpp
    settings/gt_shortcutsettingsdata.cpp
    states/gt_state.cpp
    states/gt_stategroup.cpp
    states/gt_statehandler.cpp
    states/gt_statecontainer.cpp
    gt_coreapplication.cpp
    gt_applicationpaths.cpp
    gt_executioncontext.cpp
    gt_executionenvironment.cpp
    gt_executionresult.cpp
    operations/gt_executionevent.cpp
    operations/gt_executioneventstream.cpp
    operations/gt_executioneventfilewriter.cpp
    operations/gt_operationapplystatus.cpp
    operations/gt_operationexecutioncontext.cpp
    operations/gt_stdioexecutioneventencoder.cpp
    gt_projectexecutionguard.cpp
    gt_footprint.cpp
    gt_projectanalyzer.cpp
    gt_projectdependencyanalyzer.cpp
    gt_saveprojecthelper.cpp
    gt_session.cpp
    gt_project.cpp
    gt_projectstateio.cpp
    gt_projectsettings.cpp
    settings/gt_settingsitem.cpp
    settings/gt_abstractsettings.cpp
    settings/gt_settings.cpp
    gt_coreprocessexecutor.cpp
    gt_explorermodel.cpp
    provider/gt_projectprovider.cpp
    gt_treefiltermodel.cpp
    gt_checkablestringlistmodel.cpp
    gt_coremoduleloader.cpp
    gt_runnable.cpp
    gt_objectfiltermodel.cpp
    gt_projectdiffpatch.cpp
    gt_coredatamodel.cpp
    gt_loadprojecthelper.cpp
    gt_updatechecker.cpp
    gt_abstractloadinghelper.cpp
    gt_moduleloader.cpp
    gt_modules.cpp
    gt_command.cpp
    internal/gt_moduleupgrader.cpp
    internal/gt_modulemetadata.cpp
    gt_moduleupgradeutilities.cpp
)

set(resources
    ${CMAKE_CURRENT_SOURCE_DIR}/../resources/templates/templates.qrc
)

add_library(GTlabCore ${headers} ${hdr_private} ${sources} ${resources})
add_library(GTlab::Core ALIAS GTlabCore)

target_compile_definitions(GTlabCore
    PRIVATE GT_MODULE_ID="Core" GT_EXEC_ID="Exec"
            GTLAB_MODULE_ABI="${GTLAB_MODULE_ABI}"
)

if (BUILD_SHARED_LIBS)
  target_compile_definitions(GTlabCore PRIVATE GT_CORE_DLL)
else(BUILD_SHARED_LIBS)
  target_compile_definitions(GTlabCore PUBLIC GT_CORE_LIB)
endif(BUILD_SHARED_LIBS)

target_include_directories(GTlabCore
    PUBLIC
    # includes during local build
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/operations>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/process_management>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/process_management/calculators>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/process_management/process_runner>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/process_management/helper>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/process_management/process_runner/commands>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/provider>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/settings>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/network>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/states>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/collection>

    # includes for consumer after install
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/core>"
)

set_target_properties(GTlabCore PROPERTIES AUTORCC ON)

target_link_libraries(GTlabCore
    PUBLIC
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Network
    GTlab::DataProcessor
)

gtlab_set_install_rpath(GTlabCore RELEASE_DIR "${GTLAB_INSTALL_LIBDIR}")

install(TARGETS GTlabCore
    EXPORT GTlabTargets
    RUNTIME DESTINATION "${GTLAB_INSTALL_RUNTIME_DIR}"
    LIBRARY DESTINATION "${GTLAB_INSTALL_LIBDIR}"
    ARCHIVE DESTINATION "${GTLAB_INSTALL_LIBDIR}"
)

install(FILES ${headers} DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/core")
install(FILES ${hdr_private} DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/core/internal")
######################################################################
