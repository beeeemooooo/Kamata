# The scene textures' compressed form (texture_codec.h): BC7 colour and an exact alpha. Pure (no file, no device); the only user of the vendored bc7enc.
# scene_compression.h: a scene's textures compressed at its load (by the caller's GPU encoder, or here on the processor).
add_library(kamata_render_texture_codec STATIC texture_codec.cpp scene_compression.cpp)
target_include_directories(kamata_render_texture_codec PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_texture_codec PUBLIC kamata_render_frontend kamata_core PRIVATE kamata_bc7enc)
kamata_warnings(kamata_render_texture_codec)
kamata_sanitize(kamata_render_texture_codec)
