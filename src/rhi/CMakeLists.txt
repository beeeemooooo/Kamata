# The only target that may see a graphics API (plan, section 8, Later ports).

# The RHI core imported from Fukami's GS-X (docs/research/gsx-import-audit.md), adapted.
set(KAMATA_RHI_CORE
  error.cpp
  d3d12/d3d12_accel.cpp
  d3d12/d3d12_buffer.cpp
  d3d12/d3d12_caps.cpp
  d3d12/d3d12_commands.cpp
  d3d12/d3d12_copy_layout.cpp
  d3d12/d3d12_cpu_descriptors.cpp
  d3d12/d3d12_debug_sink.cpp
  d3d12/d3d12_descriptor_set.cpp
  d3d12/d3d12_profiling.cpp
  d3d12/d3d12_scope_timer.cpp
  d3d12/d3d12_device.cpp
  d3d12/d3d12_formats.cpp
  d3d12/d3d12_layout.cpp
  d3d12/d3d12_pipeline.cpp
  d3d12/d3d12_queue.cpp
  d3d12/d3d12_removal.cpp
  d3d12/d3d12_resource_util.cpp
  d3d12/d3d12_root_sig.cpp
  d3d12/d3d12_shader_heap.cpp
  d3d12/d3d12_swapchain.cpp
  present/swapchain.cpp
  d3d12/d3d12_texture.cpp
  d3d12/d3d12_timestamps.cpp)
add_library(kamata_rhi STATIC ${KAMATA_RHI_CORE})
target_include_directories(kamata_rhi PUBLIC ${CMAKE_SOURCE_DIR}/src)

# Hooks for the RHI's tests (rhi/test_hooks.h): not part of kamata_rhi, so the program that ships holds none of it; only tests/ and tools/ may link and include it (the layering check holds the includes).
add_library(kamata_rhi_test_hooks STATIC d3d12/d3d12_test_hooks.cpp)
target_include_directories(kamata_rhi_test_hooks PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_rhi_test_hooks PUBLIC kamata_rhi)
kamata_warnings(kamata_rhi_test_hooks)
kamata_sanitize(kamata_rhi_test_hooks)

# The retire queue: portable C++ over the interface's Object, so its CPU test links this and nothing of the graphics API.
add_library(kamata_rhi_retire STATIC retire_queue.cpp)
target_include_directories(kamata_rhi_retire PUBLIC ${CMAKE_SOURCE_DIR}/src)
kamata_warnings(kamata_rhi_retire)
kamata_sanitize(kamata_rhi_retire)
target_link_libraries(kamata_rhi PUBLIC kamata_rhi_retire)

# The resource-state arithmetic of use(): no device, no command list, only the API's headers (the CPU test links this and nothing else).
add_library(kamata_rhi_state STATIC d3d12/d3d12_state_tracker.cpp d3d12/d3d12_states.cpp)
target_include_directories(kamata_rhi_state PUBLIC ${CMAKE_SOURCE_DIR}/src)
kamata_warnings(kamata_rhi_state)
kamata_sanitize(kamata_rhi_state)
target_link_libraries(kamata_rhi PUBLIC kamata_rhi_state)

include(Shaders)
target_link_libraries(kamata_rhi PRIVATE kamata_core d3d12 dxgi dwmapi)
kamata_warnings(kamata_rhi)
kamata_sanitize(kamata_rhi)

# FSR 2.2.1's temporal upscaler (K9 AA1): AMD's host code and Direct3D 12 backend (third_party/fsr2), the nine passes' HLSL baked here with DXC, and the glue under d3d12/fsr that hands the backend its blobs.
# The defines are the one permutation served to every device (depth reversed, vectors at the render size and not jittered, LDR colour, the reference Lanczos, FP32, no wave operations in
# the luminance pyramid).
set(KAMATA_FSR2_SHADERS ${CMAKE_SOURCE_DIR}/third_party/fsr2/src/ffx-fsr2-api/shaders)
file(GLOB KAMATA_FSR2_SHADER_HEADERS ${KAMATA_FSR2_SHADERS}/*.h)
kamata_shaders(kamata_rhi INCLUDE_DIRS ${KAMATA_FSR2_SHADERS} SHARED_HEADERS ${KAMATA_FSR2_SHADER_HEADERS})
# The defines are in one file, d3d12/fsr/fsr2_defines.txt, which scripts/gen_fsr2_bindings.py reads too (it makes d3d12/fsr/fsr2_bindings.inc from the same compile; the CTest
# `fsr2_bindings_current` checks the committed table against this build's DXC).
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/d3d12/fsr/fsr2_defines.txt KAMATA_FSR2_DEFINES)
set(KAMATA_FSR2_DXC_ARGS -Wno-for-redefinition -Wno-ambig-lit-shift)
foreach(define IN LISTS KAMATA_FSR2_DEFINES)
  list(APPEND KAMATA_FSR2_DXC_ARGS -D${define})
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/d3d12/fsr/fsr2_defines.txt)
foreach(pass depth_clip reconstruct_previous_depth lock accumulate rcas compute_luminance_pyramid autogen_reactive tcr_autogen)
  kamata_bake_shader(kamata_rhi ${KAMATA_FSR2_SHADERS}/ffx_fsr2_${pass}_pass.hlsl CS cs_6_5 g_fsr2_${pass}_cs
    DXC_ARGS ${KAMATA_FSR2_DXC_ARGS} -DFFX_FSR2_OPTION_APPLY_SHARPENING=0)
endforeach()
kamata_bake_shader(kamata_rhi ${KAMATA_FSR2_SHADERS}/ffx_fsr2_accumulate_pass.hlsl CS cs_6_5 g_fsr2_accumulate_sharpen_cs
  DXC_ARGS ${KAMATA_FSR2_DXC_ARGS} -DFFX_FSR2_OPTION_APPLY_SHARPENING=1)
target_sources(kamata_rhi PRIVATE d3d12/fsr/fsr2_shaders.cpp d3d12/fsr/fsr2_upscaler.cpp d3d12/dlss/dlss_upscaler.cpp)
# DLSS through Streamline (K9 AA2): the headers only (third_party/streamline); NVIDIA's DLLs are loaded at run time from the player's folder and never linked or shipped.
target_include_directories(kamata_rhi PRIVATE ${CMAKE_SOURCE_DIR}/third_party/streamline/include)
target_link_libraries(kamata_rhi PRIVATE kamata_fsr2)   # private: FSR 2's include directory and the API libraries do not leak to what links the RHI

# The capability smoke test: what the renderer needs of a GPU, on every hardware adapter. Only the RHI's interface (rhi/gpu.h) is
# used here. Registered as a CTest test by tests/CMakeLists.txt (label gpu; exit code 77 is a skip).
add_executable(kamata_rhi_caps_smoke
  caps_smoke/main.cpp caps_smoke/harness.cpp caps_smoke/check_formats.cpp caps_smoke/check_scene.cpp
  caps_smoke/check_indirect.cpp caps_smoke/check_raytrace.cpp caps_smoke/check_raytrace_ranges.cpp)
target_link_libraries(kamata_rhi_caps_smoke PRIVATE kamata_rhi kamata_core)
kamata_warnings(kamata_rhi_caps_smoke)
kamata_sanitize(kamata_rhi_caps_smoke)
kamata_shaders(kamata_rhi_caps_smoke
  INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/caps_smoke
  SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/caps_smoke/caps_layout.h ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rhi_samplers.hlsli)
kamata_bake_shader(kamata_rhi_caps_smoke ${CMAKE_CURRENT_SOURCE_DIR}/caps_smoke/shaders/scene.hlsl main_vs vs_6_5 g_scene_vs)
kamata_bake_shader(kamata_rhi_caps_smoke ${CMAKE_CURRENT_SOURCE_DIR}/caps_smoke/shaders/scene.hlsl main_ps ps_6_5 g_scene_ps)
kamata_bake_shader(kamata_rhi_caps_smoke ${CMAKE_CURRENT_SOURCE_DIR}/caps_smoke/shaders/indirect.hlsl main_vs vs_6_5 g_indirect_vs)
kamata_bake_shader(kamata_rhi_caps_smoke ${CMAKE_CURRENT_SOURCE_DIR}/caps_smoke/shaders/indirect.hlsl main_ps ps_6_5 g_indirect_ps)
kamata_bake_shader(kamata_rhi_caps_smoke ${CMAKE_CURRENT_SOURCE_DIR}/caps_smoke/shaders/rayq.hlsl main_cs cs_6_5 g_rayq_cs)
kamata_bake_shader(kamata_rhi_caps_smoke ${CMAKE_CURRENT_SOURCE_DIR}/caps_smoke/shaders/rayq_geom.hlsl main_cs cs_6_5 g_rayq_geom_cs)

# Tracy zones and the profile build: `kamata_profile` (cmake/KamataProfile.cmake).
target_link_libraries(kamata_rhi PRIVATE kamata_profile)

# WinPixEventRuntime (MIT), the PIX markers of named scopes: the profile preset; cmake/WinPix.cmake copies the DLL beside every executable.
if(KAMATA_PIX)
  target_link_libraries(kamata_rhi PRIVATE WinPixEventRuntime)
  target_compile_definitions(kamata_rhi PRIVATE KAMATA_PIX=1)
endif()

# The state bookkeeping of use() on the CPU, with no device (register row D12). Under src/rhi because it includes the backend's private headers.
kamata_add_test(rhi_state_tracker_unit kamata_rhi_state_tracker_tests SOURCES internal_tests/state_tracker_test.cpp LIBS kamata_rhi_state)

# The swap chain on every hardware adapter, on a window that is made and never shown (label gpu; exit code 77: nothing could run).
add_executable(kamata_rhi_swapchain_tests present/swapchain_test.cpp)
target_link_libraries(kamata_rhi_swapchain_tests PRIVATE kamata_rhi kamata_core)
kamata_warnings(kamata_rhi_swapchain_tests)
kamata_sanitize(kamata_rhi_swapchain_tests)

# The retire queue on the CPU (register row D09): the queue's own library and an object that is not a resource, no device and no graphics API.
kamata_add_test(rhi_retire_queue_unit kamata_rhi_retire_queue_tests SOURCES internal_tests/retire_queue_test.cpp LIBS kamata_rhi_retire)
set_tests_properties(rhi_retire_queue_unit PROPERTIES TIMEOUT 60)  # a release moved inside the lock hangs or aborts the test: fail it, do not wait

# The committed binding table of FSR 2's shaders is what this build's DXC makes of the defines (K9 AA1: it must not drift from the baked shaders).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME fsr2_bindings_current COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/gen_fsr2_bindings.py --check --dxc ${KAMATA_DXC})
  set_tests_properties(fsr2_bindings_current PROPERTIES TIMEOUT 120)
endif()
