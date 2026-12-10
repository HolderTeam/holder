include("${CMAKE_CURRENT_LIST_DIR}/french-translation-model.cmake")

if(NOT IS_ABSOLUTE "${STAGING_DIR}")
  message(FATAL_ERROR "Set STAGING_DIR to an absolute build staging directory.")
endif()
file(MAKE_DIRECTORY "${STAGING_DIR}")

if(ARCHIVE)
  file(SHA256 "${ARCHIVE}" actual_sha256)
  if(NOT actual_sha256 STREQUAL HOLDER_FRENCH_MODEL_SHA256)
    message(FATAL_ERROR "The supplied French translation archive has the wrong SHA-256.")
  endif()
else()
  set(ARCHIVE "${STAGING_DIR}/${HOLDER_FRENCH_MODEL_ARCHIVE_NAME}")
  file(DOWNLOAD
    "https://data.argosopentech.com/argospm/v1/${HOLDER_FRENCH_MODEL_ARCHIVE_NAME}"
    "${ARCHIVE}" EXPECTED_HASH "SHA256=${HOLDER_FRENCH_MODEL_SHA256}"
    TLS_VERIFY ON TIMEOUT 180)
endif()

set(upstream "translate-fr_en-1_9")
list(TRANSFORM HOLDER_FRENCH_MODEL_FILES PREPEND "${upstream}/")
file(ARCHIVE_EXTRACT INPUT "${ARCHIVE}" DESTINATION "${STAGING_DIR}" PATTERNS
  ${HOLDER_FRENCH_MODEL_FILES})

set(model "${STAGING_DIR}/fr-en")
file(REMOVE_RECURSE "${model}")
file(RENAME "${STAGING_DIR}/${upstream}" "${model}")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/french-translation-NOTICE.txt" DESTINATION "${model}")
file(WRITE "${model}/.archive-sha256" "${HOLDER_FRENCH_MODEL_SHA256}\n")
