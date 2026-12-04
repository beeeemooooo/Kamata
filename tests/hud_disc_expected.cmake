# The counts and digests of `kamata hud-art` over the disc (docs/BASELINES.md "K3 R5, slice 1" and "K3 R5, needle"). Included by hud_disc_tests.cmake (the
# folder, or the CHD alone) and by disc_tests.cmake (the CHD pass of the equality test, which asserts the same constants).
set(hud_expected --expect kinds=27 --expect kinds_without_files=0 --expect kinds_not_composed=0 --expect sprites_written=4976 --expect sprites_unwritten=2854
                 --expect digest=dfc176901ac225b1 --expect needle_kinds=15 --expect needle_files=11 --expect needle_failures=0 --expect needle_strips=209 --expect needle_vertices=1049
                 --expect needle_digest=e2db519c440523df
                 --expect art_sheets=23 --expect art_sprites=221 --expect art_failures=0 --expect art_digest=0203de09c6c4400f)
