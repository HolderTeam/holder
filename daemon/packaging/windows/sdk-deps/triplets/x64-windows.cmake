set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)

# The Windows SentencePiece port supports static linkage only.
if(PORT STREQUAL "sentencepiece")
    set(VCPKG_LIBRARY_LINKAGE static)
endif()
