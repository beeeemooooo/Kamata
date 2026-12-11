# bc7enc (MIT or public domain, Richard Geldreich, Jr.): the BC7 block encoder and decoder of bc7enc_rdo, compiled from source (third_party/PROVENANCE.md, PROVENANCE.md here).
# Only `src/render/texture_codec` links it. Warnings are off for this target only: it is outside code.
add_library(kamata_bc7enc STATIC bc7enc.cpp bc7decomp.cpp)
target_include_directories(kamata_bc7enc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(MSVC)
  target_compile_options(kamata_bc7enc PRIVATE /W0)
else()
  target_compile_options(kamata_bc7enc PRIVATE -w)
endif()
kamata_sanitize(kamata_bc7enc)
