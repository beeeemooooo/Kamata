# AMD FidelityFX Super Resolution 2.2.1 (MIT): the host code and the Direct3D 12 backend, compiled from source (third_party/PROVENANCE.md). The backend's shaders are
# not here: src/rhi bakes the HLSL with DXC and supplies `fsr2GetPermutationBlobByIndexDX12` (src/rhi/d3d12/fsr). Warnings are off for this target only: it is AMD's code.
add_library(kamata_fsr2 STATIC
  src/ffx-fsr2-api/ffx_assert.cpp
  src/ffx-fsr2-api/ffx_fsr2.cpp
  src/ffx-fsr2-api/dx12/ffx_fsr2_dx12.cpp)
target_include_directories(kamata_fsr2 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/ffx-fsr2-api)
target_link_libraries(kamata_fsr2 PUBLIC d3d12 dxgi)
target_compile_definitions(kamata_fsr2 PRIVATE _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING NOMINMAX)
if(MSVC)
  target_compile_options(kamata_fsr2 PRIVATE /W0)
endif()
kamata_sanitize(kamata_fsr2)
