# WinPix.cmake -- WinPixEventRuntime (MIT), the PIX event markers of named GPU scopes (third_party/PROVENANCE.md). Only when KAMATA_PIX is on (the profile
# preset); every other build has no PIX code and no DLL.
#
#   include(WinPix)   # from the top CMakeLists.txt, before any add_subdirectory: defines the imported target WinPixEventRuntime (headers, import library)
#                     # and makes every executable made afterwards copy WinPixEventRuntime.dll beside itself
include_guard(GLOBAL)

if(KAMATA_PIX)
  include(FetchContent)
  FetchContent_Declare(winpix
    URL https://api.nuget.org/v3-flatcontainer/winpixeventruntime/1.0.240308001/winpixeventruntime.1.0.240308001.nupkg
    URL_HASH SHA256=726acc93d6968e2146261a1e415521747d50ad69894c2b42b5d0d4c29fd66ec4
    DOWNLOAD_NAME winpixeventruntime.zip # a nupkg is a zip; CMake unpacks by the extension
    SOURCE_DIR ${CMAKE_SOURCE_DIR}/local/deps/winpix-src
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(winpix)
  add_library(WinPixEventRuntime SHARED IMPORTED GLOBAL)
  set_target_properties(WinPixEventRuntime PROPERTIES
    IMPORTED_LOCATION ${winpix_SOURCE_DIR}/bin/x64/WinPixEventRuntime.dll
    IMPORTED_IMPLIB ${winpix_SOURCE_DIR}/bin/x64/WinPixEventRuntime.lib
    INTERFACE_INCLUDE_DIRECTORIES ${winpix_SOURCE_DIR}/Include/WinPixEventRuntime)

  # Every executable of the build tree gets the DLL beside it: add_executable is wrapped (CMake keeps the original as _add_executable), because a
  # POST_BUILD command can only be added to a target in the directory that made it, and a test that reaches the RHI through a library and was never
  # listed would otherwise fail to start (STATUS_DLL_NOT_FOUND), in this preset only.
  macro(add_executable _name)
    _add_executable(${_name} ${ARGN})
    set(_kamata_exe_args ${ARGN}) # a macro's ARGN is text, not a list variable
    if(NOT "IMPORTED" IN_LIST _kamata_exe_args AND NOT "ALIAS" IN_LIST _kamata_exe_args)
      add_custom_command(TARGET ${_name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:WinPixEventRuntime> $<TARGET_FILE_DIR:${_name}>)
    endif()
  endmacro()
endif()
