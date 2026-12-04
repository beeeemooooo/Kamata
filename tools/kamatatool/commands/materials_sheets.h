#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

inline constexpr const char* kSheetsUsage = "usage: kamatatool materials sheets <disc> (--course N | --all) --out <dir> [--cars] [--threads N]\n";

// materials sheets <disc> (--course N | --all) --out <dir> [--cars] [--threads N]: RT plan piece M1. Contact sheets of the textures M0 left (and of its conflicts), for the labels; written under `dir`
// (a git-ignored folder: nothing here is committed, rule M-1). Per course, `dir/course-NN/`: `sheet-KK.png` of the keys with no signal or a conflict (8 x 8 cells of 128 x 128, the texture's first level, the
// rectangle its draws sample, by nearest, over a checker that shows alpha; the cell's number in a margin outside the picture) and `sheets.tsv`; and `page-KK.png` / `pages.tsv`, the same for the facade
// (`glass_redrawn_base`) and conflict keys but showing the whole texture page with the sampled rectangle outlined (the context set, in place of a frame crop). `--cars` (and `--all`) also write
// `dir/cars/sheet-KK.png` and `sheets.tsv` for the cars' textures of all 18 models. Exit 0, 2 usage or a disc that cannot be read.
int runMaterialsSheets(std::span<const std::string_view> args);

}  // namespace kamata::tool
