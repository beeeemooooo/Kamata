# The Phase 0 probe of the wheel (RRV-arcade/FFB-PROBE.md): what SDL sees of the wheel and its
# haptics, and a slow, weak constant force on each axis so that a person can say which one turns it.
# A console program of its own, built only with the windowed host (it needs the SDL3 the host fetches):
#   cmake --build local/build/msvc-release --target ffb_probe
add_executable(ffb_probe ffb_probe.cpp)
target_link_libraries(ffb_probe PRIVATE SDL3::SDL3-static)
kamata_warnings(ffb_probe)
kamata_sanitize(ffb_probe)
