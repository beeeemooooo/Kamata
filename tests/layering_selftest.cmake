# Proves the layering check can fail: plants violations in a scratch tree and
# expects CheckLayering.cmake to reject each one, then accepts the allowed ones.
set(_cases
  "src/sim/a.cpp|#include <windows.h>"
  "src/render/a.cpp|#include <d3d12.h>"
  "src/ui/a.cpp|#include <SDL3/SDL.h>"
  "src/sim/b.cpp|#include <immintrin.h>"
  "src/core/c.h|#include <intrin.h>"
  "tests/t.cpp|#include <windows.h>"
  "tools/x/y.cpp|#include <d3d12.h>"
  "src/sim/d.cpp|#include \"rhi/rhi.h\""
  "src/rhi/caps_smoke/a.cpp|#include <d3d12.h>"
  "src/render/a1.mm|#import <Metal/Metal.h>"
  "src/render/a2.mm|@import Metal"
  "src/render/a3.cpp|#include <Metal/Metal.hpp>"
  "src/ui/a4.cpp|#include <IOKit/hid/IOHIDManager.h>"
  "src/sim/a5.cpp|#include <unistd.h>"
  "src/view/a6.cpp|#include <sys/file.h>"
  "tools/x/a7.mm|#import <AppKit/AppKit.h>"
  "src/rhi/caps_smoke/a8.mm|#import <Metal/Metal.h>"
  "src/host/a9.cpp|#include <mach/mach_time.h>"
  "src/rhi/caps_smoke/b.cpp|#include \"rhi/d3d12/d3d12_impl.h\""
  "src/rhi/caps_smoke/c.cpp|#include \"rhi/retire_queue.h\""
  "src/rhi/caps_smoke/d.cpp|#include \"sim/step.h\""
  "src/core/e.cpp|#include \"assets/chd.h\""
  "src/render/f.cpp|#include \"rhi/d3d12/d3d12_impl.h\""
  "src/render/g.cpp|#include \"rhi/retire_queue.h\""
  "src/core/h.cpp|#include \"sim/fp_probe.h\""
  "src/rhi/i.cpp|#include \"sim/fp_probe.h\""
  "src/rhi/j.cpp|#include \"assets/chd.h\""
  "src/sim/k.cpp|#include \"thunks/car_map.h\""
  "src/sim/l.cpp|#include \"tree_machine.h\""
  "src/core/m.cpp|#include \"oracle_import/oracle_tree.h\""
  "src/assets/n.cpp|#include \"sim/car.h\""
  "src/assets/o.cpp|#include \"rhi/gpu.h\""
  "src/assets/s.cpp|#include \"load/race_data_load.h\""
  "src/sim/t.cpp|#include \"load/race_data_load.h\""
  "src/core/u.cpp|#include \"load/race_data_load.h\""
  "src/rhi/v.cpp|#include \"load/race_data_load.h\""
  "src/render/y.cpp|#include \"load/race_data_load.h\""
  "src/audio/z.cpp|#include \"load/race_data_load.h\""
  "src/ui/z2.cpp|#include \"load/race_data_load.h\""
  "src/load/i.cpp|#include <immintrin.h>"
  "src/load/w.cpp|#include \"rhi/gpu.h\""
  "src/load/x.cpp|#include <windows.h>"
  "src/sim/p.cpp|#include <libchdr/chd.h>"
  "tools/q.cpp|#include <libchdr/chd.h>"
  "src/assets/r.cpp|#include <libchdr/chd.h>"
  "src/sim/vw.cpp|#include \"view/view_facts.h\""
  "src/core/vw.cpp|#include \"view/view_facts.h\""
  "src/assets/vw.cpp|#include \"view/view_facts.h\""
  "src/load/vw.cpp|#include \"view/view_facts.h\""
  "src/rhi/vw.cpp|#include \"view/view_facts.h\""
  "src/view/a.cpp|#include \"sim/car_record.h\""
  "src/view/b.cpp|#include \"assets/release.h\""
  "src/view/c.cpp|#include \"load/race_data_load.h\""
  "src/view/d.cpp|#include \"rhi/gpu.h\""
  "src/view/e.cpp|#include \"render/frame.h\""
  "src/view/f.cpp|#include \"host/view_adapter.h\""
  "src/view/g.cpp|#include <immintrin.h>"
  "src/view/h.cpp|#include <windows.h>"
  "src/view/libm.cpp|auto f = std::acos(0.5f)"
  "src/sim/libm.cpp|auto f = std::sin (0.5f)"
  "src/core/libm.cpp|auto f = std::pow(0.5f, 2.0f)"
  "src/view/libm2.cpp|auto f = sinf(0.5f)"
  "src/sim/libm2.cpp|auto f = ::cos(0.5f)"
  "src/core/libm2.cpp|auto f = std::sinf(0.5f)"
  "src/view/g2.cpp|#include \"assets/release.h\""
  "src/view/g3.cpp|#include <libchdr/chd.h>"
  "src/view/g4.cpp|#include \"newlayer/thing.h\""
  "src/sim/fl1.cpp|#include \"flow/flow.h\""
  "src/core/fl2.cpp|#include \"flow/flow.h\""
  "src/assets/fl3.cpp|#include \"flow/flow.h\""
  "src/load/fl4.cpp|#include \"flow/flow.h\""
  "src/rhi/fl5.cpp|#include \"flow/flow.h\""
  "src/view/fl6.cpp|#include \"flow/flow.h\""
  "src/render/fl7.cpp|#include \"flow/flow.h\""
  "src/ui/fl8.cpp|#include \"flow/flow.h\""
  "src/audio/fl9.cpp|#include \"flow/flow.h\""
  "src/flow/up1.cpp|#include \"sim/step.h\""
  "src/flow/up2.cpp|#include \"load/race_data_load.h\""
  "src/flow/up3.cpp|#include \"host/race_loop.h\""
  "src/flow/up4.cpp|#include \"rhi/gpu.h\""
  "src/flow/up5.cpp|#include \"render/frame.h\""
  "src/flow/up6.cpp|#include \"ui/logo_screen.h\""
  "src/flow/up7.cpp|#include \"view/view_facts.h\""
  "src/flow/up8.cpp|#include \"assets/release.h\""
  "src/flow/up9.cpp|#include <windows.h>"
  "src/flow/in1.cpp|#include <immintrin.h>"
  "src/flow/libm.cpp|auto f = std::sin(0.5f)"
  "src/render/h.cpp|#include \"host/view_adapter.h\""
  "src/ui/h.cpp|#include \"host/view_adapter.h\""
  "src/ui/u1.cpp|#include \"sim/car_record.h\""
  "src/ui/u2.cpp|#include \"assets/logo_file.h\""
  "src/ui/u3.cpp|#include \"render/layer2d.h\""
  "src/ui/u4.cpp|#include <immintrin.h>"
  "src/ui/u5.cpp|auto f = std::sin(0.5f)"
  "src/ui/u6.cpp|#include \"core/profile.h\""
  "src/ui/menu/kit/m1.cpp|#include \"sim/car_record.h\""
  "src/ui/menu/kit/m2.cpp|#include \"load/race_data_load.h\""
  "src/ui/menu/machine/m3.cpp|#include \"assets/logo_file.h\""
  "src/ui/menu/machine/m4.cpp|#include \"rhi/gpu.h\""
  "src/ui/menu/screens/main_menu/m5.cpp|#include \"render/layer2d.h\""
  "src/ui/menu/screens/main_menu/m6.cpp|#include \"flow/flow.h\""
  "src/ui/menu/screens/main_menu/m7.cpp|#include \"host/view_adapter.h\""
  "src/ui/menu/kit/m8.cpp|static int counter = 0"
  "src/ui/menu/kit/m9.cpp|static int cached = compute()"
  "src/ui/menu/machine/m10.cpp|thread_local int slot = 0"
  "tests/menu/t1.cpp|#include \"sim/car_record.h\""
  "tests/menu/t2.cpp|#include \"load/race_data_load.h\""
  "tests/menu/t3.cpp|#include \"assets/logo_file.h\""
  "tests/menu/t4.cpp|#include \"rhi/gpu.h\""
  "tests/menu/t5.cpp|#include \"render/layer2d.h\""
  "tests/menu/t6.cpp|#include \"flow/flow.h\""
  "tests/menu/t7.cpp|#include \"host/view_adapter.h\""
  "src/host/view_adapter.cpp|#include <SDL3/SDL.h>"
  "src/host/frame_log_sink.cpp|#include <windows.h>"
  "src/host/view_adapter.h|#include <windows.h>"
  "src/host/race_session.cpp|#include <SDL3/SDL.h>"
  "src/host/race_command.h|#include <d3d12.h>"
  "src/host/sub/deeper.cpp|#include <SDL3/SDL.h>"
  "src/host/live/live_run.cpp|#include <SDL3/SDL.h>"
  "src/host/live/sound_ring_use.cpp|#include <SDL3/SDL.h>"
  "src/host/audio_engine.cpp|#include \"sim/events.h\""
  "src/host/audio_ring.h|#include \"sim/sound_report.h\""
  "src/host/sound_assets.cpp|#include \"sim/sim_data.h\""
  "src/host/sound_assets.h|#include \"sim/sim_data.h\""
  "src/host/sound_wants.cpp|#include \"audio/bank_samples.h\""
  "src/host/sound_wants.h|#include \"audio/command.h\""
  "src/host/race_runner.cpp|#include \"rhi/gpu.h\""
  "src/render/sm.cpp|#include \"sim/events.h\""
  "src/render/frontend/ui.cpp|#include \"ui/logo/logo_screen.h\""
  "src/sim/prof.h|#include \"core/profile.h\""
  "src/view/prof.cpp|#include \"core/profile.h\""
  "src/render/frontend/prof.cpp|#include \"core/profile.h\""
  "src/render/hud/prof.cpp|#include \"core/profile.h\""
  "src/render/post/plan/prof.cpp|#include \"core/profile.h\""
  "src/render/present/plan/prof.cpp|#include \"core/profile.h\""
  "src/render/present_internal.cpp|#include \"rhi/present/d3d12_swapchain.h\""
  "src/render/frontend/r.cpp|#include \"rhi/gpu.h\""
  "src/render/frontend/r2.cpp|#include \"rhi/layout.h\""
  "src/render/frontend/libm.cpp|auto f = std::tan(0.5f)"
  "src/render/frontend/h.cpp|#include \"host/view_adapter.h\""
  "src/render/frontend/up.cpp|#include \"render/hud/hud_draw.h\""
  "src/render/hud/needle_angle.cpp|#include \"rhi/gpu.h\""
  "src/render/hud/needle_angle.h|auto f = std::tan(0.5f)"
  "src/render/post/plan/taa_plan.cpp|#include \"rhi/gpu.h\""
  "src/render/post/plan/taa_plan.h|auto f = std::tan(0.5f)"
  "src/render/present/plan/pacer.cpp|#include \"rhi/gpu.h\""
  "src/render/present/plan/pacer.h|auto f = std::exp(0.5f)"
  "src/sim/w1.cpp|#include <Windows.h>"
  "src/render/w2.cpp|#include <WINDOWS.H>"
  "src/sim/w3.cpp|#include <d3dcommon.h>"
  "src/render/w4.cpp|#include <wrl/client.h>"
  "src/ui/w5.cpp|#include <dwmapi.h>"
  "src/audio/w6.cpp|#include <pix3.h>"
  "src/render/w7.cpp|#include <tracy/TracyD3D12.hpp>"
  "src/host/race_w8.cpp|#include <Windows.h>"
  "tests/w9.cpp|#include <Windows.h>"
  "src/render/rel.cpp|#include \"../core/hash.h\""
  "src/core/rel2.cpp|#include \"../sim/step.h\""
  "tests/rel3.cpp|#include \"../check.h\""
  "src/host/view_adapter.cpp|auto f = std::sin(0.5f)"
  "src/host/view_adapter.h|auto f = atan2f(1.0f, 2.0f)"
  "src/audio/a1.cpp|#include \"sim/step.h\""
  "src/audio/a2.cpp|#include \"view/view_facts.h\""
  "src/sim/ca1.cpp|#include \"career/record.h\""
  "src/core/ca2.cpp|#include \"career/record.h\""
  "src/assets/ca3.cpp|#include \"career/record.h\""
  "src/load/ca4.cpp|#include \"career/record.h\""
  "src/rhi/ca5.cpp|#include \"career/record.h\""
  "src/view/ca6.cpp|#include \"career/record.h\""
  "src/flow/ca7.cpp|#include \"career/record.h\""
  "src/audio/ca8.cpp|#include \"career/record.h\""
  "src/render/ca9.cpp|#include \"career/record.h\""
  "src/render/menu/ca10.cpp|#include \"career/save_store.h\""
  "src/ui/logo/ca11.cpp|#include \"career/record.h\""
  "src/career/c1.cpp|#include \"sim/step.h\""
  "src/career/c2.cpp|#include \"view/menu_calls.h\""
  "src/career/c3.cpp|#include \"ui/menu/scene_load_gates.h\""
  "src/career/c4.cpp|#include \"host/view_adapter.h\""
  "src/career/c5.cpp|#include \"assets/release.h\""
  "src/career/c6.cpp|#include <immintrin.h>"
  "src/career/c7.cpp|auto f = std::sin(0.5f)"
  "src/career/c8.cpp|#include <windows.h>"
  "src/career/c9.cpp|#include \"core/profile.h\""
  "src/audio/a3.cpp|#include \"render/frame.h\""
  "src/audio/a4.cpp|#include \"host/view_adapter.h\""
  "src/audio/a5.cpp|#include \"rhi/gpu.h\""
  "src/host/th1.cpp|#include \"rhi/test_hooks.h\""
  "src/render/th2.cpp|#include \"rhi/test_hooks.h\""
  "src/audio/a6.cpp|#include \"ui/logo/logo_screen.h\""
  "src/audio/a7.cpp|#include \"load/race_data_load.h\""
  "src/audio/a8.cpp|#include \"flow/flow.h\""
  "src/audio/a9.cpp|#include \"core/profile.h\""
  "src/render/au1.cpp|#include \"audio/mixer.h\""
  "src/sim/au2.cpp|#include \"audio/command.h\""
  "src/assets/au3.cpp|#include \"audio/command.h\""
  "src/core/au4.cpp|#include \"audio/command.h\""
  "src/ui/au5.cpp|#include \"audio/command.h\""
  "src/flow/au8.cpp|#include \"audio/command.h\""
  "src/view/au9.cpp|#include \"audio/command.h\""
  "src/rhi/au10.cpp|#include \"audio/command.h\""
  "src/host/sound_device_both.cpp|#include \"sim/step.h\"
#include \"audio/mixer.h\""
  "src/load/au7.cpp|#include \"audio/command.h\""
  "src/host/sound_adapter_extra.cpp|#include \"sim/step.h\"
#include \"audio/command.h\""
  "src/audio/imm.cpp|#include <immintrin.h>"
  "src/audio/libm.cpp|auto f = std::sin(0.5f)"
  "src/audio/win.cpp|#include <windows.h>"
  "src/host/both.cpp|#include \"sim/step.h\"\n#include \"view/view_facts.h\""
  "src/host/other_adapter.cpp|#include \"sim/step.h\"
#include \"view/view_facts.h\""
  "src/host/view_adapter_extra.cpp|#include \"sim/step.h\"\n#include \"view/view_facts.h\""
  "src/host/results_adapter.cpp|#include \"sim/step.h\"\n#include \"view/view_facts.h\"")   # the results adapter is gone: its name is no exemption (designed-screens-ok)
foreach(c IN LISTS _cases)
  string(REPLACE "|" ";" parts "${c}")
  list(GET parts 0 path)
  list(GET parts 1 text)
  file(REMOVE_RECURSE ${TEST_TMP})
  file(WRITE ${TEST_TMP}/${path} "${text}\n")
  execute_process(COMMAND ${CMAKE_COMMAND} -DKAMATA_SOURCE_DIR=${TEST_TMP}
                          -P ${KAMATA_SOURCE_DIR}/cmake/CheckLayering.cmake
                  RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
  if(rc EQUAL 0)
    message(FATAL_ERROR "Layering check accepted: ${path}: ${text}")
  endif()
endforeach()

file(REMOVE_RECURSE ${TEST_TMP})
file(WRITE ${TEST_TMP}/src/rhi/ok.cpp "#include <d3d12.h>\n#include <Windows.h>\n#include <d3dcommon.h>\n#include <wrl/client.h>\n#include <dwmapi.h>\n#include <pix3.h>\n#include <tracy/TracyD3D12.hpp>\n")
file(WRITE ${TEST_TMP}/src/host/live/ok_dwm.cpp "#include <dwmapi.h>\n#include <Windows.h>\n")
file(WRITE ${TEST_TMP}/src/host/view_adapter_ok_maths.cpp "float f(float x) { return std::sqrt(x); }\n")
file(WRITE ${TEST_TMP}/src/host/live/window.cpp "#include <SDL3/SDL.h>\n#include <windows.h>\n")
file(WRITE ${TEST_TMP}/src/host/live/sound_device.cpp "#include <SDL3/SDL.h>\n")
file(WRITE ${TEST_TMP}/src/host/live/ok_device.cpp "#include \"rhi/gpu.h\"\n#include \"rhi/present/swapchain.h\"\n")
file(WRITE ${TEST_TMP}/src/host/main.cpp "#include <SDL3/SDL.h>\n")
file(WRITE ${TEST_TMP}/src/sim/ok.cpp "#include <cstdint>\n")
file(WRITE ${TEST_TMP}/src/career/ok.cpp "#include \"core/outcome.h\"\n#include \"career/record.h\"\n#include <cstdint>\n")
file(WRITE ${TEST_TMP}/src/ui/menu/ok_career.cpp "#include \"career/record.h\"\n#include \"view/logo_frame.h\"\n")
file(WRITE ${TEST_TMP}/src/host/ok_career.cpp "#include \"career/save_store.h\"\n")
file(WRITE ${TEST_TMP}/tests/career/ok.cpp "#include \"career/codec.h\"\n")
file(WRITE ${TEST_TMP}/src/load/ok.cpp "#include \"core/outcome.h\"\n#include \"sim/sim_data.h\"\n#include \"assets/release.h\"\n")
file(WRITE ${TEST_TMP}/src/flow/ok.cpp "#include \"core/outcome.h\"\n#include \"flow/mode.h\"\n#include <cstdint>\n")
file(WRITE ${TEST_TMP}/src/host/ok_flow.cpp "#include \"flow/flow.h\"\n")
file(WRITE ${TEST_TMP}/src/host/ok_load.cpp "#include \"load/race_data_load.h\"\n")
file(WRITE ${TEST_TMP}/tests/ok_hooks.cpp "#include \"rhi/test_hooks.h\"\n")
file(WRITE ${TEST_TMP}/tools/ok_hooks.cpp "#include \"rhi/test_hooks.h\"\n")
file(WRITE ${TEST_TMP}/src/render/ok.cpp "#include \"rhi/gpu.h\"\n#include \"rhi/layout.h\"\n#include \"rhi/error.h\"\n#include \"rhi/present/swapchain.h\"\n")
file(WRITE ${TEST_TMP}/src/ui/ok.cpp "#include \"core/vec4.h\"
#include \"view/logo_frame.h\"
#include \"ui/logo/logo_screen.h\"
")
file(WRITE ${TEST_TMP}/src/view/ok.cpp "#include \"core/vec4.h\"\n#include \"view/view_facts.h\"\n")
file(WRITE ${TEST_TMP}/src/render/ok_view.cpp "#include \"view/view_facts.h\"\n#include \"rhi/gpu.h\"\n#include \"assets/release.h\"\n")
file(WRITE ${TEST_TMP}/src/host/view_adapter.cpp "#include \"sim/step.h\"\n#include \"view/view_facts.h\"\n")
file(WRITE ${TEST_TMP}/src/host/view_adapter.h "#include \"sim/step.h\"\n#include \"view/view_facts.h\"\n")
file(WRITE ${TEST_TMP}/src/host/ok_sim_only.cpp"#include \"sim/step.h\"\n")
file(WRITE ${TEST_TMP}/tests/v4/ok_both.cpp "#include \"sim/step.h\"\n#include \"view/view_facts.h\"\n")
file(WRITE ${TEST_TMP}/src/render/frontend/ok.cpp "#include \"view/view_facts.h\"
#include \"assets/release.h\"
#include \"core/trig.h\"
float f(float x) { return std::sqrt(x); }
")
file(WRITE ${TEST_TMP}/src/view/maths_ok.cpp "float f(float x) { return std::sqrt(x) + std::fabs(x); }\n")
file(WRITE ${TEST_TMP}/src/rhi/caps_smoke/ok.cpp "#include \"rhi/gpu.h\"\n#include \"rhi/layout.h\"\n#include \"rhi/error.h\"\n#include \"rhi/caps_smoke/check.h\"\n#include \"core/hash.h\"\n#include <cstdio>\n#include \"g_scene_vs.h\"\n")
file(WRITE ${TEST_TMP}/src/rhi/inner.cpp "#include \"rhi/retire_queue.h\"\n")
file(WRITE ${TEST_TMP}/src/assets/chd_sector_reader.cpp "#include <libchdr/chd.h>\n#include \"core/outcome.h\"\n")
file(WRITE ${TEST_TMP}/src/audio/ok.cpp "#include \"core/hash.h\"
#include \"assets/sound/sound_sample.h\"
#include \"audio/command.h\"
#include <cstdint>
")
file(WRITE ${TEST_TMP}/src/host/sound_device.cpp "#include \"audio/mixer.h\"
#include \"audio/bank_samples.h\"
")
file(WRITE ${TEST_TMP}/src/host/sound_streams.cpp "#include \"sim/sound_event.h\"
#include \"audio/command.h\"
")
file(WRITE ${TEST_TMP}/src/host/sound_adapter.cpp "#include \"sim/step.h\"
#include \"audio/command.h\"
")
file(WRITE ${TEST_TMP}/tests/v4/ok_audio.cpp "#include \"sim/step.h\"
#include \"audio/mixer.h\"
")
file(WRITE ${TEST_TMP}/tools/x/ok_audio.cpp "#include \"audio/mixer.h\"
")
file(WRITE ${TEST_TMP}/tools/study/ok.cpp "#include <windows.h>\n")
execute_process(COMMAND ${CMAKE_COMMAND} -DKAMATA_SOURCE_DIR=${TEST_TMP}
                        -P ${KAMATA_SOURCE_DIR}/cmake/CheckLayering.cmake
                RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "Layering check rejected allowed includes")
endif()
file(REMOVE_RECURSE ${TEST_TMP})
