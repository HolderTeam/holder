execute_process(
  COMMAND "${NM}" --dynamic --defined-only "${LIBRARY}"
  RESULT_VARIABLE status
  OUTPUT_VARIABLE exports
  ERROR_VARIABLE diagnostic
)
if(NOT status STREQUAL "0")
  message(FATAL_ERROR "Could not inspect CTranslate2's ELF exports: ${diagnostic}")
endif()
if(exports MATCHES "[ \t][^ \t\n]*(6spdlog|3fmt)")
  message(FATAL_ERROR
    "CTranslate2 exports bundled spdlog/fmt symbols. Rebuild it with "
    "daemon/cmake/ctranslate2-elf.map as documented in daemon/README.md.")
endif()
