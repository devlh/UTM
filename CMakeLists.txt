cmake_minimum_required(VERSION 3.22)
project(cutefish-utm VERSION 4.7.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Native Cutefish OS UI toolkit & PackageKit client
find_package(CutefishToolkit REQUIRED)
find_package(CutefishClients REQUIRED COMPONENTS packagekit)

set(UTM_CUTEFISH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Cutefish")

add_library(utm-cutefish-core STATIC
    ${UTM_CUTEFISH_DIR}/src/utm_config.cpp
    ${UTM_CUTEFISH_DIR}/src/qemu_system.cpp
    ${UTM_CUTEFISH_DIR}/src/qemu_installer.cpp
    ${UTM_CUTEFISH_DIR}/src/qmp_client.cpp
    ${UTM_CUTEFISH_DIR}/src/rfb_client.cpp
    ${UTM_CUTEFISH_DIR}/src/vm_instance.cpp
)

target_include_directories(utm-cutefish-core PUBLIC
    ${UTM_CUTEFISH_DIR}/src
)

target_compile_definitions(utm-cutefish-core PUBLIC
    UTM_SOURCE_ICONS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Icons"
)

target_link_libraries(utm-cutefish-core PUBLIC
    Cutefish::Toolkit
    Cutefish::ToolkitBase
    Cutefish::PackageKitClient
)

add_library(utm-cutefish-ui STATIC
    ${UTM_CUTEFISH_DIR}/src/vm_display_view.cpp
    ${UTM_CUTEFISH_DIR}/src/wizard_dialog.cpp
    ${UTM_CUTEFISH_DIR}/src/settings_dialog.cpp
    ${UTM_CUTEFISH_DIR}/src/main_window.cpp
)

target_link_libraries(utm-cutefish-ui PUBLIC
    utm-cutefish-core
)

add_executable(cutefish-utm
    ${UTM_CUTEFISH_DIR}/src/main.cpp
)

target_link_libraries(cutefish-utm PRIVATE
    utm-cutefish-ui
)

enable_testing()

add_executable(utm-core-test
    ${UTM_CUTEFISH_DIR}/tests/utm_core_test.cpp
)
target_link_libraries(utm-core-test PRIVATE utm-cutefish-core)
add_test(NAME utm-core COMMAND utm-core-test)

add_executable(utm-ui-test
    ${UTM_CUTEFISH_DIR}/tests/utm_ui_test.cpp
)
target_link_libraries(utm-ui-test PRIVATE utm-cutefish-ui)
add_test(NAME utm-ui COMMAND utm-ui-test)

include(GNUInstallDirs)

install(TARGETS cutefish-utm
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES ${UTM_CUTEFISH_DIR}/data/cutefish-utm.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

install(FILES ${UTM_CUTEFISH_DIR}/data/cutefish-utm.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)

install(FILES ${UTM_CUTEFISH_DIR}/data/cutefish-utm-mime.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages
)

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Icons/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/cutefish-utm/icons
    FILES_MATCHING PATTERN "*.png"
)
