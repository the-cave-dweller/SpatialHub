# CPack wraps the files staged by package-native.sh and adds distribution-specific ELF dependencies.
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
set(CPACK_DEBIAN_PACKAGE_DEPENDS "curl, ffmpeg, libcap2-bin, pkexec, udev, xdg-utils, zstd")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "qml6-module-qtmultimedia")

set(CPACK_RPM_PACKAGE_RELEASE 1)
set(CPACK_RPM_PACKAGE_LICENSE "CC-BY-NC-SA-4.0")
set(CPACK_RPM_PACKAGE_REQUIRES "curl, /usr/bin/ffmpeg, /usr/bin/pkexec, xdg-utils, zstd")
