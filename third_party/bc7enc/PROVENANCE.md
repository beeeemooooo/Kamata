# bc7enc (from bc7enc_rdo)

- Upstream: https://github.com/richgel999/bc7enc_rdo, commit `b9438627eef73a1157e84201b6fa6eb2ffd6d9f0` (2026-07-30), the head of its default branch on 2026-12-10.
- Licence: `LICENSE`. These files are under MIT or public domain, at the user's choice (MIT is the one relied on). Copyright (c) 2020-2021 Richard Geldreich, Jr. The repository's `bc7e.ispc` is Apache-2.0 and LodePNG has its own licence; **neither is here**.
- How it got here: `git clone --depth 1` into `local/third/bc7enc_rdo` (not committed) with the owner's OK (2026-12-10, the memory audit's BC7 spike, then plan decision D1). Four files were copied byte for byte:

| File | SHA-256 |
|---|---|
| `bc7enc.cpp` | `8060ced7992267cbde0cff97e369955b250cfde2558af22645b69bfc29576e39` |
| `bc7enc.h` | `5a31d20d41d6fe87b4c2946b64566ab0fe7ba08533ceb2ce70faf955e617960c` |
| `bc7decomp.cpp` | `c63d5256cf4bec79565a75f54f87fcfd08f81578e78a31aec790b696f6eda4f2` |
| `bc7decomp.h` | `b87ad29d4c518d02fdeb9389847573a23e272ca38e2f160aa811b52e76305608` |
| `LICENSE` | `47ca20db86dab3b95255780d7c1f1328716c167d34cdf23a7225aa6bc6ca88b3` |

- The hashes are of the files as cloned on Windows, with CRLF line endings. The repository stores them with LF (`.gitattributes`); nothing else differs.
- **Left out:**
  - the ISPC encoder (`bc7e.ispc`) and the bundled `ispc.exe`, which was never run;
  - the RDO encoder (`rdo_bc_encoder`, `ert`), `rgbcx`, LodePNG, miniz, `bc7decomp_ref.cpp`, the sample program and its build files.
- Nothing in it comes from an emulator; the name scan finds nothing.
- Use: `src/render/texture_codec` encodes each scene texture's colour to BC7 (modes 1, 5, 6 and 7), and decodes it in the tests. `CMakeLists.txt` here builds `kamata_bc7enc` with its warnings off.
