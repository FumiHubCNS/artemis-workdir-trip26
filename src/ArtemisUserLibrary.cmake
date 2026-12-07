# Shared build setup for the imported detector libraries.
find_package(ROOT REQUIRED CONFIG)
find_program(ARTEMIS_CONFIG NAMES artemis-config REQUIRED)
execute_process(COMMAND ${ARTEMIS_CONFIG} --cflags
  OUTPUT_VARIABLE ARTEMIS_CFLAGS OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${ARTEMIS_CONFIG} --libs
  OUTPUT_VARIABLE ARTEMIS_LIBS OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
separate_arguments(ARTEMIS_CFLAGS NATIVE_COMMAND "${ARTEMIS_CFLAGS}")
separate_arguments(ARTEMIS_LIBS NATIVE_COMMAND "${ARTEMIS_LIBS}")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

function(add_artemis_user_library target)
  set(headers "")
  foreach(source IN LISTS ARGN)
    get_filename_component(name "${source}" NAME_WE)
    list(APPEND headers "${CMAKE_CURRENT_SOURCE_DIR}/${name}.h")
  endforeach()
  ROOT_GENERATE_DICTIONARY(G__${target} ${headers}
    LINKDEF "${CMAKE_CURRENT_SOURCE_DIR}/linkdef_user.h"
    OPTIONS ${ARTEMIS_CFLAGS})
  add_library(${target} SHARED ${ARGN} "${CMAKE_CURRENT_BINARY_DIR}/G__${target}.cxx")
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_compile_options(${target} PRIVATE ${ARTEMIS_CFLAGS} -Wall -Wextra)
  target_link_libraries(${target} PRIVATE ${ARTEMIS_LIBS}
    ROOT::Core ROOT::RIO ROOT::Tree ROOT::TreePlayer ROOT::Geom)
endfunction()
