# Installed files, and the .deb made by "cpack -G DEB".
include(GNUInstallDirs)

# The notices that the bundled libraries' licenses ask us to pass on.
set(_notices ${CMAKE_BINARY_DIR}/THIRD-PARTY-LICENSES.txt)
file(WRITE ${_notices} "blipSIP contains or uses the software below. blipSIP itself is GPL-3.0, see LICENSE.\n")
function(_notice title file)
  file(READ "${file}" text)
  file(APPEND ${_notices} "\n\n======== ${title} ========\n\n${text}")
endfunction()
set(_pj ${pjproject_SOURCE_DIR})
set(_aec3 ${_pj}/third_party/webrtc_aec3)
_notice("PJSIP (GPL-2.0 or later)" ${_pj}/COPYING)
_notice("Speex and SpeexDSP" ${_pj}/third_party/speex/COPYING)
_notice("libsrtp" ${_pj}/third_party/srtp/LICENSE)
_notice("libresample" ${_pj}/third_party/resample/COPYING)
_notice("WebRTC" ${_aec3}/LICENSE)
_notice("WebRTC patent grant" ${_aec3}/PATENTS)
_notice("RNNoise" ${_aec3}/src/third_party/rnnoise/COPYING)
_notice("Ooura FFT" ${_aec3}/src/common_audio/third_party/ooura/LICENSE)
_notice("spl_sqrt_floor" ${_aec3}/src/common_audio/third_party/spl_sqrt_floor/LICENSE)
_notice("Abseil, and OpenSSL (https://www.openssl.org), both under the Apache License 2.0"
  ${_aec3}/src/absl/LICENSE)
_notice("QtKeychain" ${PROJECT_SOURCE_DIR}/packaging/licenses/QtKeychain.txt)
_notice("Qt (https://www.qt.io, source at https://download.qt.io), under the LGPL 3.0"
  ${PROJECT_SOURCE_DIR}/packaging/licenses/LGPL-3.0.txt)

install(TARGETS blipsip RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(UNIX AND NOT APPLE)
  install(FILES packaging/blipsip.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES packaging/blipsip.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
  install(FILES README.md DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/blipsip)
  install(FILES ${_notices} DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/blipsip)
  install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/blipsip RENAME copyright)
endif()

set(CPACK_PACKAGE_NAME blipsip)
set(CPACK_PACKAGE_VENDOR blipSIP)
set(CPACK_PACKAGE_CONTACT "blipSIP <https://github.com/galijas/blipSIP>")
set(CPACK_PACKAGE_HOMEPAGE_URL https://github.com/galijas/blipSIP)
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Lightweight SIP softphone for testing")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
  "Run a single SIP phone or many side by side, with bulk setup from a\n CSV file. Meant for testing PBXs, and usable as an everyday softphone.")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION comm)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# ALSA reaches PulseAudio and PipeWire through a plugin; the others are for
# native Wayland windows and for saving secrets.
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "libasound2-plugins, qt6-wayland, libsecret-1-0, gnome-keyring | org.freedesktop.secrets")
include(CPack)
