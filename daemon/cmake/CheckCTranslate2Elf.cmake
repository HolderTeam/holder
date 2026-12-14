# Verify the ELF signature and ET_DYN in the file's byte order before running nm.
# GNU nm --dynamic can report success with no output for an archive.
file(READ "${LIBRARY}" elf_ident LIMIT 6 HEX)
file(READ "${LIBRARY}" elf_type OFFSET 16 LIMIT 2 HEX)
if(NOT ((elf_ident MATCHES "^7f454c460[12]01$" AND elf_type STREQUAL "0300") OR
        (elf_ident MATCHES "^7f454c460[12]02$" AND elf_type STREQUAL "0003")))
  message(FATAL_ERROR "CTranslate2 must be an ELF shared library: ${LIBRARY}")
endif()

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
    "daemon/packaging/build-ctranslate2.sh as documented in daemon/docs/document-processing.md.")
endif()
