cmake_minimum_required(VERSION 3.21)
project(rostudio VERSION 0.42.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(ROSTUDIO_QT_COMPONENTS Core Gui Network Qml Quick QuickControls2 WebEngineQuick Test)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # The XDG portal file chooser (Linux desktops) speaks D-Bus; other
  # platforms use the native dialogs in nativefilepicker.cpp instead.
  list(APPEND ROSTUDIO_QT_COMPONENTS DBus)
else()
  list(APPEND ROSTUDIO_QT_COMPONENTS Widgets)
endif()
find_package(Qt6 REQUIRED COMPONENTS ${ROSTUDIO_QT_COMPONENTS})

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB rostudio_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM rostudio_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  list(REMOVE_ITEM rostudio_sources ${CMAKE_SOURCE_DIR}/src/nativefilepicker.cpp
                                    ${CMAKE_SOURCE_DIR}/src/nativefilepicker.h)
else()
  list(REMOVE_ITEM rostudio_sources ${CMAKE_SOURCE_DIR}/src/portalfilepicker.cpp
                                    ${CMAKE_SOURCE_DIR}/src/portalfilepicker.h)
endif()
add_library(rostudio_core STATIC ${rostudio_sources})
target_include_directories(rostudio_core PUBLIC src)
target_link_libraries(rostudio_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::WebEngineQuick)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_libraries(rostudio_core PUBLIC Qt6::DBus)
else()
  target_link_libraries(rostudio_core PUBLIC Qt6::Widgets)
endif()
if(MSVC)
  target_compile_options(rostudio_core PUBLIC /W4)
else()
  target_compile_options(rostudio_core PUBLIC -Wall -Wextra)
endif()
target_compile_definitions(rostudio_core PUBLIC ROSTUDIO_VERSION="${PROJECT_VERSION}")

add_executable(rostudio src/main.cpp src/resources.qrc)
target_link_libraries(rostudio PRIVATE rostudio_core)
if(APPLE)
  set_target_properties(rostudio PROPERTIES MACOSX_BUNDLE TRUE)
endif()

# A minimal stdio LSP server, used only by rostudio_tests.
add_executable(fake_lsp tests/fake_lsp.cpp)
target_link_libraries(fake_lsp PRIVATE Qt6::Core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(rostudio_tests tests/rostudio_tests.cpp src/resources.qrc)
target_link_libraries(rostudio_tests PRIVATE rostudio_core Qt6::Test)
add_dependencies(rostudio_tests fake_lsp)
add_test(NAME rostudio_tests COMMAND rostudio_tests)
set_tests_properties(rostudio_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS rostudio RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} BUNDLE DESTINATION .)
install(FILES share/rostudio.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/rostudio.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/rostudio)
