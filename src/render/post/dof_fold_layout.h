// Shared by dof_pass.cpp and dof_fold.hlsl: the descriptor set of the depth of field's round trips, folded onto the grid (docs/behaviour/depth-of-field.md 4.1).
// Macros only, so both languages can include it.
#pragma once

#define DOF_FOLD_SLOT_COLOUR 0    // Texture2D<float4>: the scene colour as the grade left it (the picture before the first round trip: nothing writes it until the last draw)
#define DOF_FOLD_SLOT_DEPTH 1     // Texture2D<float>: the scene's depth (the mask is worked out from it)
#define DOF_FOLD_SLOT_DOWN 2      // the picture's mean on the grid (the first trip's down draw); its alpha: the cell's mask when every pixel of it has the one mask, else -1
#define DOF_FOLD_SLOT_MEAN 3      // two grid pictures the later trips' means go to and are read from, in turn (DOF_FOLD_SLOT_MEAN + 0 and + 1)
#define DOF_FOLD_SLOT_BLURRED 5   // the blurred grid of trip i is entry DOF_FOLD_SLOT_BLURRED + i (seven: the most round trips)
#define DOF_FOLD_MOST_TRIPS 7
#define DOF_FOLD_SLOT_BAND 12     // the sum the last draw reads for the pixels of band b (1 to 4 the far bands, 5 to 8 the near ones) is entry DOF_FOLD_SLOT_BAND + b - 1
#define DOF_FOLD_BANDS 8
#define DOF_FOLD_SLOT_COUNT 20
