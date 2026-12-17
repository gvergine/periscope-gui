cmake_minimum_required(VERSION 3.21)
project(periscope-gui VERSION 0.1.1
        DESCRIPTION "See which files your QNX processes open, live"
        HOMEPAGE_URL "https://github.com/gvergine/periscope-gui"
        LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(PERISCOPE_BUILD_TESTS "Build the tests" ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network)
qt_standard_project_setup()

include(GNUInstallDirs)

# The PWP protocol header comes from periscope-qnx, a submodule pinned to a
# release tag.
set(PWP_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/periscope-qnx/include)
if(NOT EXISTS ${PWP_INCLUDE_DIR}/pwp/pwp.h)
    message(FATAL_ERROR "third_party/periscope-qnx is empty: run `git submodule update --init` "
                        "(or clone with --recurse-submodules)")
endif()

# Code shared by the app and the tests.
add_library(periscope_core STATIC
    src/EventStore.cpp src/EventStore.h
    src/EventModel.cpp src/EventModel.h
    src/PwpClient.cpp src/PwpClient.h
    src/Capture.cpp src/Capture.h)
target_include_directories(periscope_core PUBLIC src ${PWP_INCLUDE_DIR})
target_link_libraries(periscope_core PUBLIC Qt6::Widgets Qt6::Network)
target_compile_definitions(periscope_core PUBLIC PERISCOPE_VERSION="${PROJECT_VERSION}")

set(APP_SOURCES src/main.cpp src/MainWindow.cpp src/MainWindow.h)
if(WIN32)
    list(APPEND APP_SOURCES resources/periscope.rc)
endif()
if(APPLE)
    set(MACOSX_BUNDLE_ICON_FILE periscope.icns)
    set(APP_ICON ${CMAKE_CURRENT_SOURCE_DIR}/assets/brand/macos/periscope.icns)
    set_source_files_properties(${APP_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    list(APPEND APP_SOURCES ${APP_ICON})
endif()

qt_add_executable(periscope WIN32 MACOSX_BUNDLE ${APP_SOURCES})
target_link_libraries(periscope PRIVATE periscope_core)
set_target_properties(periscope PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME Periscope
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.gvergine.periscope
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    OUTPUT_NAME $<IF:$<PLATFORM_ID:Darwin>,Periscope,periscope>)

qt_add_resources(periscope "brand"
    PREFIX /brand
    BASE assets/brand/png
    FILES
        assets/brand/png/app-icon-16.png
        assets/brand/png/app-icon-32.png
        assets/brand/png/app-icon-48.png
        assets/brand/png/app-icon-64.png
        assets/brand/png/app-icon-128.png
        assets/brand/png/app-icon-256.png)

# ---------------------------------------------------------------- install
if(APPLE)
    install(TARGETS periscope BUNDLE DESTINATION .)
else()
    install(TARGETS periscope RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(WIN32 OR APPLE)
    # Runs windeployqt / macdeployqt at install time so packages carry Qt.
    qt_generate_deploy_app_script(TARGET periscope
        OUTPUT_SCRIPT deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR)
    install(SCRIPT ${deploy_script})
else()
    install(FILES packaging/linux/periscope.desktop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(DIRECTORY assets/brand/linux/hicolor/
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor)
endif()

# ---------------------------------------------------------------- packages
set(CPACK_PACKAGE_NAME periscope)
set(CPACK_PACKAGE_VENDOR "Periscope")
set(CPACK_PACKAGE_CONTACT "https://github.com/gvergine/periscope-gui")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY Periscope)
set(CPACK_RESOURCE_FILE_LICENSE ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE)
set(CPACK_PACKAGE_EXECUTABLES periscope Periscope)

if(WIN32)
    set(CPACK_GENERATOR NSIS)
    set(CPACK_NSIS_MUI_ICON ${CMAKE_CURRENT_SOURCE_DIR}/assets/brand/windows/periscope.ico)
    set(CPACK_NSIS_MUI_UNIICON ${CMAKE_CURRENT_SOURCE_DIR}/assets/brand/windows/periscope.ico)
    set(CPACK_NSIS_INSTALLED_ICON_NAME bin\\\\periscope.exe)
    set(CPACK_NSIS_DISPLAY_NAME Periscope)
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_CREATE_ICONS_EXTRA
        "CreateShortCut '$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Periscope.lnk' '$INSTDIR\\\\bin\\\\periscope.exe'")
elseif(APPLE)
    set(CPACK_GENERATOR DragNDrop)
    set(CPACK_DMG_VOLUME_NAME Periscope)
    set(CPACK_PACKAGE_ICON ${CMAKE_CURRENT_SOURCE_DIR}/assets/brand/macos/periscope.icns)
else()
    set(CPACK_GENERATOR DEB)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_SECTION devel)
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
endif()
include(CPack)

# ---------------------------------------------------------------- tests
if(PERISCOPE_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    qt_add_executable(test_core tests/test_core.cpp)
    target_link_libraries(test_core PRIVATE periscope_core Qt6::Test)
    add_test(NAME core COMMAND test_core)
    set_tests_properties(core PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
