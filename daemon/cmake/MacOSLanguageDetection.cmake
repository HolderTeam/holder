include(ExternalProject)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

enable_language(C)
find_program(holder_make make REQUIRED)
set(exttextcat_install "${CMAKE_CURRENT_BINARY_DIR}/libexttextcat/install")
set(exttextcat_library "${exttextcat_install}/lib/libexttextcat-2.0.a")
set(exttextcat_include "${exttextcat_install}/include")
set(HOLDER_LANGUAGE_FINGERPRINTS_DIR "${exttextcat_install}/share/libexttextcat")
set(exttextcat_cflags -O2)
foreach(arch IN LISTS CMAKE_OSX_ARCHITECTURES)
  string(APPEND exttextcat_cflags " -arch ${arch}")
endforeach()

# Use upstream's generated configure script and keep the library static so
# staged daemons only need to carry the fingerprint files.
ExternalProject_Add(holder_exttextcat_build
  PREFIX "${CMAKE_CURRENT_BINARY_DIR}/libexttextcat"
  INSTALL_DIR "${exttextcat_install}"
  URL https://dev-www.libreoffice.org/src/libexttextcat-3.4.8.tar.xz
  URL_HASH SHA256=93eb89fd4fc8f565806354e100e778b3ac9a24e5fc04c24e6a83fb1e9b6c9d59
  # The upstream fingerprint install rule globs the source directory.
  BUILD_IN_SOURCE ON
  CONFIGURE_COMMAND "${CMAKE_COMMAND}" -E env
    "CC=${CMAKE_C_COMPILER}" "CFLAGS=${exttextcat_cflags}"
    "SDKROOT=${CMAKE_OSX_SYSROOT}" "MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}"
    <SOURCE_DIR>/configure --prefix=<INSTALL_DIR> --disable-shared --enable-static --disable-werror
  BUILD_COMMAND "${holder_make}" install
  BUILD_BYPRODUCTS "${exttextcat_library}" "${HOLDER_LANGUAGE_FINGERPRINTS_DIR}/fpdb.conf"
    "${HOLDER_LANGUAGE_FINGERPRINTS_DIR}/fr.lm"
  INSTALL_COMMAND ""
)

file(MAKE_DIRECTORY "${exttextcat_include}")
add_library(holder_exttextcat STATIC IMPORTED)
set_target_properties(holder_exttextcat PROPERTIES
  IMPORTED_LOCATION "${exttextcat_library}"
  INTERFACE_INCLUDE_DIRECTORIES "${exttextcat_include}"
)
add_dependencies(holder_exttextcat holder_exttextcat_build)

ExternalProject_Get_Property(holder_exttextcat_build SOURCE_DIR)
set(fingerprint_install_dir "${CMAKE_INSTALL_DATADIR}/holder-daemon/language-fingerprints")
install(DIRECTORY "${HOLDER_LANGUAGE_FINGERPRINTS_DIR}/" DESTINATION "${fingerprint_install_dir}"
  COMPONENT holder-language-detection)
install(FILES "${SOURCE_DIR}/LICENSE" "${SOURCE_DIR}/README" DESTINATION "${fingerprint_install_dir}"
  COMPONENT holder-language-detection)
