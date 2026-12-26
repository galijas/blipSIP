# PJSIP, built from a pinned commit as static libraries.
# Audio only, G.711 only: everything else is switched off to keep blipSIP small.
include(FetchContent)

# These change struct layouts and array sizes in PJSIP's headers, so PJSIP and
# blipSIP must be compiled with the same values.
set(BLIPSIP_MAX_PHONES 128)
add_compile_definitions(
  PJSUA_MAX_ACC=${BLIPSIP_MAX_PHONES}
  PJSUA_MAX_CALLS=${BLIPSIP_MAX_PHONES}
  PJSUA_MAX_CONF_PORTS=300
  PJ_IOQUEUE_MAX_HANDLES=1024
  PJMEDIA_HAS_VIDEO=0
)

set(BUILD_SHARED_LIBS OFF)
set(BUILD_TESTING OFF)
set(PJ_BUILD_APPS OFF CACHE BOOL "" FORCE)
# WebRTC's current echo canceller, which also has automatic gain for quiet microphones.
set(PJMEDIA_WITH_WEBRTC_AEC3 ON CACHE BOOL "" FORCE)
set(PJMEDIA_WITH_WEBRTC_AEC OFF CACHE BOOL "" FORCE)
foreach(opt
    PJNATH_WITH_UPNP PJMEDIA_WITH_VIDEO PJMEDIA_WITH_L16_CODEC PJMEDIA_WITH_GSM_CODEC
    PJMEDIA_WITH_SPEEX_CODEC PJMEDIA_WITH_ILBC_CODEC PJMEDIA_WITH_G722_CODEC
    PJMEDIA_WITH_G7221_CODEC PJMEDIA_WITH_OPENCORE_AMRNB_CODEC
    PJMEDIA_WITH_OPENCORE_AMRWB_CODEC PJMEDIA_WITH_SILK_CODEC PJMEDIA_WITH_OPUS_CODEC
    PJMEDIA_WITH_BCG729_CODEC PJMEDIA_WITH_LYRA_CODEC)
  set(${opt} OFF CACHE BOOL "" FORCE)
endforeach()

# Always OpenSSL: with PJSIP's other TLS backends, SRTP keys come from a weak
# random number generator.
set(PJLIB_WITH_SSL openssl CACHE STRING "" FORCE)
if(WIN32)
  set(OPENSSL_USE_STATIC_LIBS ON)
  add_compile_definitions(PJ_AUTO_LINK_SSL_LIBS=0) # CMake names the libraries
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(PJLIB_WITH_IOQUEUE epoll CACHE STRING "" FORCE)
endif()

FetchContent_Declare(pjproject
  GIT_REPOSITORY https://github.com/pjsip/pjproject.git
  GIT_TAG bd4a7189d83d94237b6f42f3b8274664dbe6ff94 # 2.18
  EXCLUDE_FROM_ALL SYSTEM)
FetchContent_MakeAvailable(pjproject)
