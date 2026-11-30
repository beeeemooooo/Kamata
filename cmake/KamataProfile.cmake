# The profiler (core/profile.h): `kamata_profile` is what a target with CPU zones, or the RHI's GPU zones, links. In the profile build (KAMATA_TRACY) it carries Tracy (BSD-3-Clause)
# and the definition KAMATA_TRACY=1; elsewhere it is empty. On-demand, so a run with no viewer attached does not pile up events.
add_library(kamata_profile INTERFACE)

if(KAMATA_TRACY)
  include(FetchContent)
  set(TRACY_ENABLE ON CACHE BOOL "" FORCE)
  set(TRACY_ON_DEMAND ON CACHE BOOL "" FORCE)
  set(TRACY_ONLY_LOCALHOST ON CACHE BOOL "" FORCE)
  set(TRACY_NO_BROADCAST ON CACHE BOOL "" FORCE)
  set(TRACY_NO_SYSTEM_TRACING ON CACHE BOOL "" FORCE)
  set(TRACY_NO_SAMPLING ON CACHE BOOL "" FORCE)
  set(TRACY_NO_CONTEXT_SWITCH ON CACHE BOOL "" FORCE)
  set(TRACY_NO_CALLSTACK ON CACHE BOOL "" FORCE)
  FetchContent_Declare(tracy
    URL https://github.com/wolfpld/tracy/archive/30997d5ca6bb632cc10807a1da8a6d3de0aeeb3c.tar.gz
    URL_HASH SHA256=e9d527343623435de954a72ad211a1ae4b205cb877d5cc81b8bd505aac0a2cde
    SOURCE_DIR ${CMAKE_SOURCE_DIR}/local/deps/tracy-src
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(tracy)
  target_link_libraries(kamata_profile INTERFACE Tracy::TracyClient)
  target_compile_definitions(kamata_profile INTERFACE KAMATA_TRACY=1)
endif()
