# Stage the Apache-2.0 Tesseract models used by portable backend packages.
# Keep the upstream revision and SHA-256 pins together.
if(NOT IS_ABSOLUTE "${DESTINATION}")
  message(FATAL_ERROR "Set DESTINATION to the absolute path of the staged tessdata directory.")
endif()

set(upstream "https://raw.githubusercontent.com/tesseract-ocr/tessdata_fast/65727574dfcd264acbb0c3e07860e4e9e9b22185")
file(MAKE_DIRECTORY "${DESTINATION}")

# One bad answer from the server must not fail a whole build.
function(stage name sha256)
  foreach(pause 5 15 30 0)
    file(DOWNLOAD "${upstream}/${name}" "${DESTINATION}/${name}"
      STATUS status TLS_VERIFY ON TIMEOUT 60)
    list(GET status 0 code)
    if(code EQUAL 0)
      break()
    endif()
    message(STATUS "Downloading ${name} failed: ${status}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep ${pause})
  endforeach()
  if(NOT code EQUAL 0)
    message(FATAL_ERROR "Could not download ${name}: ${status}")
  endif()
  file(SHA256 "${DESTINATION}/${name}" actual)
  if(NOT actual STREQUAL sha256)
    message(FATAL_ERROR "${name} has SHA-256 ${actual}, not ${sha256}.")
  endif()
endfunction()

stage(eng.traineddata 7d4322bd2a7749724879683fc3912cb542f19906c83bcc1a52132556427170b2)
stage(fra.traineddata ced037562e8c80c13122dece28dd477d399af80911a28791a66a63ac1e3445ca)
stage(LICENSE cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30)
