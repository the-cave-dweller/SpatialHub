# CPack wraps the files staged by package-native.sh and adds distribution-specific ELF dependencies.
# package-native.sh runs it once per package with SPATIALHUB_PACKAGE=core|workshop and SPATIALHUB_VERSION in the environment.
# (3.0) Not with -D: cpack sets -D variables after it has read this file, so the branch below never saw `workshop` and the
# workshop deb and rpm came out named `spatialhub`, with an empty version in their dependency on the core.
if(DEFINED ENV{SPATIALHUB_PACKAGE})
  set(SPATIALHUB_PACKAGE "$ENV{SPATIALHUB_PACKAGE}")
endif()
if(NOT SPATIALHUB_PACKAGE)
  set(SPATIALHUB_PACKAGE core)
endif()
if(DEFINED ENV{SPATIALHUB_VERSION})
  set(CPACK_PACKAGE_VERSION "$ENV{SPATIALHUB_VERSION}")
endif()
# Plugin packages the core recommends for one minor version, so an update does not silently drop their features.
# Add `spatialhub-backgrounds` here (and in package-native.sh's recommended_plugins) when it is split out.
set(SPATIALHUB_RECOMMENDED_PLUGINS spatialhub-workshop)
list(JOIN SPATIALHUB_RECOMMENDED_PLUGINS ", " SPATIALHUB_RECOMMENDED_PLUGINS_TEXT)

set(CPACK_PACKAGE_NAME spatialhub)
set(CPACK_PACKAGE_VENDOR "SpatialHub contributors")
set(CPACK_PACKAGE_CONTACT "SpatialHub contributors")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/the-cave-dweller/SpatialHub")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A 3D and depth runtime for the Linux desktop")
set(CPACK_PACKAGE_DESCRIPTION "SpatialHub brings 2D-to-3D video, desktop depth and game effects to Linux.")
set(CPACK_PACKAGING_INSTALL_PREFIX "/")
set(CPACK_PACKAGE_RELOCATABLE OFF)

set(CPACK_DEBIAN_PACKAGE_RELEASE 1)
set(CPACK_DEBIAN_PACKAGE_SECTION video)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_RPM_PACKAGE_RELEASE 1)
# lib/odysseyvk/desktop.sha256 records the staged binaries: rpmbuild must not strip or rewrite them.
set(CPACK_RPM_SPEC_INSTALL_POST "/bin/true")
set(CPACK_RPM_PACKAGE_LICENSE "LicenseRef-SpatialHub-Personal-1.0")

if(SPATIALHUB_PACKAGE STREQUAL workshop)
  set(CPACK_PACKAGE_NAME spatialhub-workshop)
  set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "The Qt workshop window of SpatialHub")
  set(CPACK_PACKAGE_DESCRIPTION "Fine weave numbers, profiles and the camera for SpatialHub, in a Qt 6 window.")
  set(CPACK_DEBIAN_PACKAGE_SECTION utils)
  # The libraries (Qt included) come from SHLIBDEPS and rpm's automatic requirements.
  set(CPACK_DEBIAN_PACKAGE_DEPENDS "spatialhub (= ${CPACK_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
  # (3.0) /usr/bin/spatialhub-workshop belonged to the core package up to 2.6.29: dpkg may unpack this package first, so it takes
  # the file over from an older core instead of stopping on a file owned twice.
  set(CPACK_DEBIAN_PACKAGE_BREAKS "spatialhub (<< ${CPACK_PACKAGE_VERSION})")
  set(CPACK_DEBIAN_PACKAGE_REPLACES "spatialhub (<< ${CPACK_PACKAGE_VERSION})")
  set(CPACK_RPM_PACKAGE_REQUIRES "spatialhub = ${CPACK_PACKAGE_VERSION}-${CPACK_RPM_PACKAGE_RELEASE}")
else()
  set(CPACK_DEBIAN_PACKAGE_DEPENDS "curl, ffmpeg, libcap2-bin, pkexec, udev, xdg-utils, zstd")
  # (2.8.5) mpv is not linked: `spatialhub play` runs the player and the viewer opens libmpv when a wallpaper video needs it.
  set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "mpv, qml6-module-qtmultimedia, ${SPATIALHUB_RECOMMENDED_PLUGINS_TEXT}")
  set(CPACK_RPM_PACKAGE_REQUIRES "curl, /usr/bin/ffmpeg, /usr/bin/pkexec, xdg-utils, zstd")
  # CPACK_RPM_PACKAGE_RECOMMENDS needs CMake 4.1; the spec tag works with every version.
  set(CPACK_RPM_SPEC_MORE_DEFINE "Recommends: mpv, ${SPATIALHUB_RECOMMENDED_PLUGINS_TEXT}")
  # (3.6.28) ONNX Runtime is opened at run time (src/ort_runtime.h), so SHLIBDEPS and rpm's automatic requirements do not see
  # it: package-native.sh names the package it came from where this was built. Without the 2D-to-3D converter, none.
  if(DEFINED ENV{SPATIALHUB_ORT_PACKAGE} AND NOT "$ENV{SPATIALHUB_ORT_PACKAGE}" STREQUAL "")
    string(APPEND CPACK_DEBIAN_PACKAGE_DEPENDS ", $ENV{SPATIALHUB_ORT_PACKAGE}")
    string(APPEND CPACK_RPM_PACKAGE_REQUIRES ", $ENV{SPATIALHUB_ORT_PACKAGE}")
  endif()
endif()
