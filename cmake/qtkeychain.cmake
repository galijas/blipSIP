# QtKeychain: the system package on Linux, otherwise built from a pinned commit.
include(FetchContent)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(_fetch OFF)
else()
  set(_fetch ON)
endif()
option(BLIPSIP_FETCH_QTKEYCHAIN "Build QtKeychain instead of using the system's" ${_fetch})

if(NOT BLIPSIP_FETCH_QTKEYCHAIN)
  find_package(Qt6Keychain REQUIRED)
  return()
endif()

set(BUILD_WITH_QT6 ON CACHE BOOL "" FORCE)
set(BUILD_TRANSLATIONS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(qtkeychain
  GIT_REPOSITORY https://github.com/frankosterfeld/qtkeychain.git
  GIT_TAG e63da2868465db18eb35a312b2635c26fdc46923 # 0.14.0
  EXCLUDE_FROM_ALL SYSTEM)
FetchContent_MakeAvailable(qtkeychain)

# Lay the header out as an installed copy has it: <qt6keychain/keychain.h>
set(_include ${CMAKE_BINARY_DIR}/qtkeychain-include)
file(COPY ${qtkeychain_SOURCE_DIR}/keychain.h DESTINATION ${_include}/qt6keychain)
add_library(blip_keychain INTERFACE)
target_include_directories(blip_keychain SYSTEM INTERFACE ${_include} ${qtkeychain_BINARY_DIR})
target_link_libraries(blip_keychain INTERFACE qt6keychain)
add_library(Qt6Keychain::Qt6Keychain ALIAS blip_keychain)
