include(FetchContent)
enable_language(C)

FetchContent_Declare(holder_exttextcat_source
  URL https://dev-www.libreoffice.org/src/libexttextcat-3.4.8.tar.xz
  URL_HASH SHA256=93eb89fd4fc8f565806354e100e778b3ac9a24e5fc04c24e6a83fb1e9b6c9d59
)
FetchContent_MakeAvailable(holder_exttextcat_source)

set(exttextcat_source "${holder_exttextcat_source_SOURCE_DIR}")
add_library(holder_exttextcat STATIC
  "${exttextcat_source}/src/common.c"
  "${exttextcat_source}/src/fingerprint.c"
  "${exttextcat_source}/src/textcat.c"
  "${exttextcat_source}/src/utf8misc.c"
  "${exttextcat_source}/src/wg_mempool.c"
  "${CMAKE_CURRENT_LIST_DIR}/exttextcat-windows/utf8_fopen.c"
)
target_include_directories(holder_exttextcat
  PUBLIC "${exttextcat_source}/src"
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/exttextcat-windows"
)
target_compile_definitions(holder_exttextcat PRIVATE
  HAVE_CONFIG_H _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS
)

set(fingerprint_source "${exttextcat_source}/langclass")
install(DIRECTORY "${fingerprint_source}/LM/" DESTINATION language-fingerprints
  COMPONENT holder-language-detection FILES_MATCHING PATTERN "*.lm")
install(FILES "${fingerprint_source}/fpdb.conf" "${exttextcat_source}/LICENSE"
  "${exttextcat_source}/README" DESTINATION language-fingerprints
  COMPONENT holder-language-detection)

function(holder_stage_windows_fingerprints target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
      "${fingerprint_source}/LM" "$<TARGET_FILE_DIR:${target}>/language-fingerprints"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${fingerprint_source}/fpdb.conf" "$<TARGET_FILE_DIR:${target}>/language-fingerprints"
    VERBATIM)
endfunction()
