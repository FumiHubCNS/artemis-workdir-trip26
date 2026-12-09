cmake_minimum_required(VERSION 3.20)

project(
  ArtemisUserLibrary
  LANGUAGES CXX
)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# ============================================================
# User settings
# ============================================================

# CMake target name
set(USER_LIBRARY_NAME "samidare")

# Namespace used by ROOT dictionary
set(USER_LIBRARY_NAMESPACE "art")

# Output shared-object name:
#
#   "hoge"     -> libhoge.so
#
set(USER_LIBRARY_OUTPUT_NAME "samidare")

# ============================================================
# ROOT
# ============================================================

find_package(ROOT REQUIRED CONFIG)
find_package(Threads REQUIRED)
find_library(SAMIDARE_SSD_LIBRARY NAMES SSD
  HINTS "${CMAKE_CURRENT_SOURCE_DIR}/../glast-si/build" REQUIRED)

# ============================================================
# ARTEMIS
# ============================================================

find_program(
  ARTEMIS_CONFIG
  NAMES artemis-config
  REQUIRED
)

execute_process(
  COMMAND ${ARTEMIS_CONFIG} --cflags
  OUTPUT_VARIABLE ARTEMIS_CFLAGS_RAW
  OUTPUT_STRIP_TRAILING_WHITESPACE
  COMMAND_ERROR_IS_FATAL ANY
)

execute_process(
  COMMAND ${ARTEMIS_CONFIG} --libs
  OUTPUT_VARIABLE ARTEMIS_LIBS_RAW
  OUTPUT_STRIP_TRAILING_WHITESPACE
  COMMAND_ERROR_IS_FATAL ANY
)

separate_arguments(
  ARTEMIS_CFLAGS
  NATIVE_COMMAND
  "${ARTEMIS_CFLAGS_RAW}"
)

separate_arguments(
  ARTEMIS_LIBS
  NATIVE_COMMAND
  "${ARTEMIS_LIBS_RAW}"
)

# ============================================================
# Discover source files
#
# Only *.cc directly under this directory are used.
# Subdirectories such as unused/ are ignored automatically.
# ============================================================

file(
  GLOB USER_LIBRARY_SOURCES
  CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/*.cc"
)

set(USER_LIBRARY_HEADERS "")
set(USER_LIBRARY_CLASSES "")

foreach(source IN LISTS USER_LIBRARY_SOURCES)

  get_filename_component(
    class_name
    "${source}"
    NAME_WE
  )

  set(
    header
    "${CMAKE_CURRENT_SOURCE_DIR}/${class_name}.h"
  )

  if(NOT EXISTS "${header}")
    message(
      FATAL_ERROR
      "Header not found for ${class_name}: ${header}"
    )
  endif()

  if(class_name STREQUAL "TSamidareEventStore"
     OR class_name STREQUAL "TSamidareShiftEventStore"
     OR class_name STREQUAL "TSamidareRawDataFadc"
     OR class_name STREQUAL "TSamidareMappingProcessor"
     OR class_name STREQUAL "TSamidarePulseShape"
     OR class_name STREQUAL "TSamidareEventInfo"
     OR class_name STREQUAL "TSamidarePulseShapeProcessor")
    list(APPEND USER_LIBRARY_HEADERS "${header}")
    list(APPEND USER_LIBRARY_CLASSES "${USER_LIBRARY_NAMESPACE}::${class_name}")
  endif()

endforeach()

# ============================================================
# Generate LinkDef automatically
# ============================================================

set(
  USER_LIBRARY_LINKDEF
  "${CMAKE_CURRENT_BINARY_DIR}/LinkDef.h"
)

file(
  WRITE
  "${USER_LIBRARY_LINKDEF}"
  "#ifndef USER_LIBRARY_LINKDEF_H\n"
  "#define USER_LIBRARY_LINKDEF_H\n"
  "\n"
  "#ifdef __CLING__\n"
  "\n"
  "#pragma link off all globals;\n"
  "#pragma link off all classes;\n"
  "#pragma link off all functions;\n"
  "\n"
)

foreach(class IN LISTS USER_LIBRARY_CLASSES)

  file(
    APPEND
    "${USER_LIBRARY_LINKDEF}"
    "#pragma link C++ class ${class}+;\n"
  )

endforeach()

file(
  APPEND
  "${USER_LIBRARY_LINKDEF}"
  "\n"
  "#endif\n"
  "\n"
  "#endif\n"
)

# ============================================================
# ROOT dictionary
# ============================================================

set(
  USER_LIBRARY_DICTIONARY
  "G__${USER_LIBRARY_NAME}"
)

ROOT_GENERATE_DICTIONARY(
  ${USER_LIBRARY_DICTIONARY}

  ${USER_LIBRARY_HEADERS}

  LINKDEF
    ${USER_LIBRARY_LINKDEF}

  OPTIONS
    ${ARTEMIS_CFLAGS}
)

# ============================================================
# Shared library
# ============================================================

add_library(
  ${USER_LIBRARY_NAME}
  SHARED

  ${USER_LIBRARY_SOURCES}

  "${CMAKE_CURRENT_BINARY_DIR}/${USER_LIBRARY_DICTIONARY}.cxx"
)

set_target_properties(
  ${USER_LIBRARY_NAME}
  PROPERTIES
    OUTPUT_NAME "${USER_LIBRARY_OUTPUT_NAME}"
)

target_include_directories(
  ${USER_LIBRARY_NAME}
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
)

target_compile_options(
  ${USER_LIBRARY_NAME}
  PRIVATE
    ${ARTEMIS_CFLAGS}
    -Wall
    -Wextra
)

target_link_libraries(
  ${USER_LIBRARY_NAME}
  PRIVATE
    ${ARTEMIS_LIBS}

    ROOT::Core
    ROOT::RIO
    ROOT::Tree
    ROOT::TreePlayer
    ROOT::Geom
    Threads::Threads
    ${SAMIDARE_SSD_LIBRARY}
)

if(BUILD_TESTING)
  find_package(yaml-cpp REQUIRED CONFIG)
  add_executable(timestamp64_test tests/timestamp64.cc)
  target_include_directories(timestamp64_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_options(timestamp64_test PRIVATE ${ARTEMIS_CFLAGS})
  target_link_libraries(timestamp64_test PRIVATE samidare ${ARTEMIS_LIBS} ROOT::Core ROOT::RIO)
  add_test(NAME timestamp64 COMMAND timestamp64_test)
  add_executable(streaming_test tests/streaming.cc TSamidareDecoderV1.cc TSamidareStreamParser.cc)
  target_include_directories(streaming_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(streaming_test PRIVATE Threads::Threads)
  add_test(NAME streaming COMMAND streaming_test)
  add_executable(pipeline_test tests/pipeline.cc)
  target_include_directories(pipeline_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_options(pipeline_test PRIVATE ${ARTEMIS_CFLAGS})
  target_link_libraries(pipeline_test PRIVATE samidare ${SAMIDARE_SSD_LIBRARY} ${ARTEMIS_LIBS} ROOT::Core ROOT::RIO ROOT::Tree yaml-cpp::yaml-cpp)
  add_test(NAME pipeline COMMAND pipeline_test)
  add_executable(shift_test tests/shift.cc)
  target_include_directories(shift_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_options(shift_test PRIVATE ${ARTEMIS_CFLAGS} -UNDEBUG)
  target_link_libraries(shift_test PRIVATE samidare ${ARTEMIS_LIBS} ROOT::Core ROOT::RIO yaml-cpp::yaml-cpp)
  add_test(NAME shift COMMAND shift_test)
  find_program(SAMIDARE_ARTEMIS_EXECUTABLE NAMES artemis)
  if(SAMIDARE_ARTEMIS_EXECUTABLE)
    add_test(NAME shift_macro COMMAND ${SAMIDARE_ARTEMIS_EXECUTABLE}
      -l -b -q src/samidare/tests/shift_macro.C)
    set_tests_properties(shift_macro PROPERTIES
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../.." TIMEOUT 120)
  endif()
  add_executable(audit_capture tests/audit_capture.cc)
  target_include_directories(audit_capture PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_options(audit_capture PRIVATE ${ARTEMIS_CFLAGS})
  target_link_libraries(audit_capture PRIVATE samidare ${ARTEMIS_LIBS} ROOT::Core ROOT::RIO ROOT::Tree ROOT::TreePlayer yaml-cpp::yaml-cpp)
endif()

# ============================================================
# Information
# ============================================================

message(STATUS "")

option(SAMIDARE_BUILD_MPI_TOOLS "Build independent-capture MPI reconstruction tool" OFF)
message(STATUS "ARTEMIS user library")
message(STATUS "  Target:    ${USER_LIBRARY_NAME}")
message(STATUS "  Output:    lib${USER_LIBRARY_OUTPUT_NAME}${CMAKE_SHARED_LIBRARY_SUFFIX}")
message(STATUS "  Namespace: ${USER_LIBRARY_NAMESPACE}")

message(STATUS "")
message(STATUS "Classes:")

foreach(class IN LISTS USER_LIBRARY_CLASSES)
  message(STATUS "  ${class}")
endforeach()

message(STATUS "")
