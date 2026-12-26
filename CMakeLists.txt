cmake_minimum_required(VERSION 3.28)
project(blipSIP VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(BLIPSIP_TESTS "Build the tests" ON)

include(cmake/pjsip.cmake)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Svg Network)
include(cmake/qtkeychain.cmake)
qt_standard_project_setup()

qt_add_library(blipcore STATIC
  src/PhoneConfig.h src/PhoneConfig.cpp
  src/CsvImport.h src/CsvImport.cpp
  src/ConfigStore.h src/ConfigStore.cpp
  src/SecretStore.h src/SecretStore.cpp
  src/SipLog.h src/SipLog.cpp
  src/SingleInstance.h src/SingleInstance.cpp
  src/SipEngine.h src/SipEngine.cpp
  src/Phone.h src/Phone.cpp
  src/PhoneManager.h src/PhoneManager.cpp
  src/ui/Icons.h src/ui/Icons.cpp src/ui/Theme.h src/ui/Theme.cpp
  src/ui/FlowLayout.h src/ui/FlowLayout.cpp
  src/ui/PhoneCard.h src/ui/PhoneCard.cpp
  src/ui/SettingsDialog.h src/ui/SettingsDialog.cpp
  src/ui/CallAllDialog.h src/ui/CallAllDialog.cpp
  src/ui/LogWindow.h src/ui/LogWindow.cpp
  src/ui/ImportDialog.h src/ui/ImportDialog.cpp
  src/ui/MainWindow.h src/ui/MainWindow.cpp)
target_include_directories(blipcore PUBLIC src)
target_compile_definitions(blipcore PUBLIC
  QT_NO_KEYWORDS BLIPSIP_MAX_PHONES=${BLIPSIP_MAX_PHONES} BLIPSIP_VERSION="${PROJECT_VERSION}")
target_link_libraries(blipcore PUBLIC Qt6::Widgets Qt6::Svg Qt6::Network Qt6Keychain::Qt6Keychain Pj::pjsua2)
if(WIN32)
  target_compile_definitions(blipcore PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
if(NOT MSVC)
  target_compile_options(blipcore PRIVATE -Wall -Wextra)
endif()

qt_add_executable(blipsip WIN32 src/main.cpp)
if(WIN32)
  configure_file(res/blipsip.rc.in ${CMAKE_BINARY_DIR}/blipsip.rc @ONLY)
  target_sources(blipsip PRIVATE ${CMAKE_BINARY_DIR}/blipsip.rc)
endif()
target_link_libraries(blipsip PRIVATE blipcore)

include(cmake/packaging.cmake)

if(BLIPSIP_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
