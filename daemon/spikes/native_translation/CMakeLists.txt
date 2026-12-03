cmake_minimum_required(VERSION 3.24)
project(holder_native_translation_spike LANGUAGES CXX)

find_package(ctranslate2 CONFIG REQUIRED)
add_executable(ctranslate2_smoke ctranslate2_smoke.cpp)
set_target_properties(ctranslate2_smoke PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_link_libraries(ctranslate2_smoke PRIVATE CTranslate2::ctranslate2)
if(MSVC)
  target_compile_options(ctranslate2_smoke PRIVATE /utf-8)
endif()

option(BUILD_TRANSLATION_PROBE "Build the ICU and SentencePiece translation probe" ON)
if(NOT BUILD_TRANSLATION_PROBE)
  return()
endif()

find_package(ICU REQUIRED COMPONENTS i18n uc)
find_path(SENTENCEPIECE_INCLUDE_DIR sentencepiece_processor.h REQUIRED)
find_library(SENTENCEPIECE_LIBRARY NAMES sentencepiece REQUIRED)
set(SENTENCEPIECE_EXTRA_LIBRARIES "" CACHE STRING "Additional libraries required by the tokenizer")

add_executable(native_translation main.cpp)
target_compile_features(native_translation PRIVATE cxx_std_17)
target_include_directories(native_translation SYSTEM PRIVATE "${SENTENCEPIECE_INCLUDE_DIR}")
target_link_libraries(native_translation PRIVATE
  CTranslate2::ctranslate2 ICU::i18n ICU::uc "${SENTENCEPIECE_LIBRARY}"
  ${SENTENCEPIECE_EXTRA_LIBRARIES})
