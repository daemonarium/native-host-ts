cmake_minimum_required(VERSION 3.17)
project(nativeHost CXX C)

option(NATIVE_HOST_DB "Compile the db and key_store native services" OFF)

if(NATIVE_HOST_DB)
  set(CMAKE_CXX_STANDARD 26)
else()
  set(CMAKE_CXX_STANDARD 20)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Prefer the in-repo rpc and contracts so the addon matches this workspace.
# A checkout without those siblings fetches the published tags.
set(_local_rpc "${CMAKE_CURRENT_SOURCE_DIR}/../../rpc/rpc-cpp")
set(_local_contracts "${CMAKE_CURRENT_SOURCE_DIR}/../../contracts")
if(EXISTS "${_local_contracts}/include/waos/db.hpp" AND EXISTS "${_local_rpc}/src/serialization/stream_protocol.hpp")
  set(RPC_CPP_DIR "${_local_rpc}")
  if(NOT TARGET cpp_rpc)
    add_subdirectory(${_local_rpc} ${CMAKE_BINARY_DIR}/rpc-cpp)
  endif()
  if(NOT TARGET waos_db)
    add_subdirectory(${_local_contracts} ${CMAKE_BINARY_DIR}/contracts)
  endif()
else()
  if(NOT TARGET cpp_rpc)
    include(FetchContent)
    FetchContent_Declare(cpp_rpc
      GIT_REPOSITORY https://github.com/daemonarium/rpc-cpp.git
      GIT_TAG v0.3.0
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(cpp_rpc)
  endif()
  set(RPC_CPP_DIR ${cpp_rpc_SOURCE_DIR})
  if(NOT TARGET waos_db)
    include(FetchContent)
    FetchContent_Declare(waos_contracts
      GIT_REPOSITORY https://github.com/daemonarium/contracts.git
      GIT_TAG v0.1.0
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(waos_contracts)
  endif()
endif()

# node-addon-api lives next to this package, or hoisted at the stack workspace root.
set(_addon_search "${CMAKE_CURRENT_SOURCE_DIR}")
set(NODE_ADDON_API_DIR "")
foreach(_i RANGE 6)
  if(EXISTS "${_addon_search}/node_modules/node-addon-api/napi.h")
    set(NODE_ADDON_API_DIR "${_addon_search}/node_modules/node-addon-api")
    break()
  endif()
  get_filename_component(_addon_search "${_addon_search}" DIRECTORY)
endforeach()
if(NODE_ADDON_API_DIR STREQUAL "")
  message(FATAL_ERROR "node-addon-api not found. Run npm install in the stack workspace.")
endif()

# cmake-js provides CMAKE_JS_INC / CMAKE_JS_SRC when invoked via cmake-js
if(NOT DEFINED CMAKE_JS_INC)
  message(FATAL_ERROR "Build with cmake-js (npm install / cmake-js compile)")
endif()

add_library(${PROJECT_NAME} SHARED
  src/native_process_addon.cpp
  src/service_registry.cpp
  src/echo_service.cpp
  ${RPC_CPP_DIR}/src/native/native_process.cpp
  ${RPC_CPP_DIR}/src/io/circular_buffer.c
  ${CMAKE_JS_SRC}
)

set_target_properties(${PROJECT_NAME} PROPERTIES
  PREFIX ""
  SUFFIX ".node"
  OUTPUT_NAME "nativeHost"
)

target_include_directories(${PROJECT_NAME} PRIVATE
  ${RPC_CPP_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_JS_INC}
  ${NODE_ADDON_API_DIR}
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
  NAPI_VERSION=8
  NODE_ADDON_API_DISABLE_DEPRECATED
)

if(NATIVE_HOST_DB)
  target_sources(${PROJECT_NAME} PRIVATE
    src/db_service.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../db/db-cpp/src/db_native_process.cpp
  )
  target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../db/db-cpp/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../db/db-cpp/third_party/concurrentqueue
  )
  target_compile_definitions(${PROJECT_NAME} PRIVATE NATIVE_HOST_DB)
  target_link_libraries(${PROJECT_NAME} PRIVATE pthread waos_db)
  if(DEFINED ENV{P2996_COMPILER_SYSROOT} AND NOT "$ENV{P2996_COMPILER_SYSROOT}" STREQUAL "")
    set(_p2996_sysroot "$ENV{P2996_COMPILER_SYSROOT}")
  else()
    set(_p2996_sysroot "${CMAKE_CURRENT_SOURCE_DIR}/../../reflection-toolchain/sysroot")
  endif()
  # db.hpp uses reflection annotations. The experimental libc++ in the
  # reflection sysroot is what provides std::meta.
  target_compile_options(${PROJECT_NAME} PRIVATE
    -freflection
    -fparameter-reflection
    -fannotation-attributes
    -fexpansion-statements
    -nostdinc++
    "SHELL:-I${_p2996_sysroot}/usr/include/x86_64-linux-gnu/c++/v1"
    "SHELL:-I${_p2996_sysroot}/usr/include/c++/v1"
  )
  target_link_options(${PROJECT_NAME} PRIVATE
    "-L${_p2996_sysroot}/usr/lib"
    "-Wl,-rpath,${_p2996_sysroot}/usr/lib"
    -lc++
    -lc++abi
    -lunwind
  )
endif()

# Do not link libnode on Linux; cmake-js MODULE linking is sufficient
if(WIN32)
  target_link_libraries(${PROJECT_NAME} PRIVATE ${CMAKE_JS_LIB})
endif()
