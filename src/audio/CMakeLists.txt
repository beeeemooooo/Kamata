# Kamata's own mixer (K4 piece M1, docs/behaviour/audio-mixer.md): voices, envelopes and the bus over decoded samples, a pure function of ordered commands. Sits on core and assets;
# nothing in it knows the simulation, a device or the disc. The host's adapter is what feeds it. Integer arithmetic, built under the simulation's float rules for the hash.
add_library(kamata_audio STATIC mixer.cpp voice_bank.cpp reverb_bus.cpp envelope_run.cpp output_hash.cpp pitch.cpp reverb.cpp reverb_core.cpp reverb_resampler.cpp stream_player.cpp stream_source.cpp)
target_include_directories(kamata_audio PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_audio PUBLIC kamata_core kamata_assets)
kamata_sim_target(kamata_audio)
kamata_warnings(kamata_audio)
kamata_sanitize(kamata_audio)
