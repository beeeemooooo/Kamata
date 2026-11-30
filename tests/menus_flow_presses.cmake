# The presses of a hidden flow run that walks from the logo through the game's menus into a race (fast boot C; shared by `host_live_smoke` and `host_fast_boot_determinism`), by the flow's tick:
# - Start at 340, 380 and 420: the logo, the cinematic and the title (the title's Start at 380 leads to the menus' entry, the game's `0x24D1D8`: 94 ticks behind "Now Loading");
# - the menus' first tick is the flow's 506 (observed); from there the recorded Grand Prix path of docs/status/k8/h1.md: Start every 30 menus ticks up to 1590 and Right at 435 (the menus choose the race at
#   their tick 1502);
# - in the race (its first tick is about the flow's 2189): Start at 2489 opens the game's pause, Down, Down and Confirm at 2650 retire it, and the race starts again (K8 H3).
# `--ticks 700` counts the race's ticks, the retired run's and the new one's together.
set(_menus_first_tick 506)
set(_menus_presses --press start@340 --press start@380 --press start@420)
foreach(_t RANGE 30 1590 30)
  math(EXPR _at "${_t} + ${_menus_first_tick}")
  list(APPEND _menus_presses --press start@${_at})
endforeach()
math(EXPR _at "435 + ${_menus_first_tick}")
list(APPEND _menus_presses --press right@${_at} --press start@2489 --press down@2600 --press down@2620 --press confirm@2650)
set(_menus_race_ticks 700)
