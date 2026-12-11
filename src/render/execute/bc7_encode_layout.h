// Shared by the GPU BC7 encoder's C++ (bc7_gpu_encoder.cpp) and its HLSL (shaders/bc7_encode.hlsl): where things are in the pass's descriptor set. Macros only, so both languages can include it.
#pragma once

#define BC7_SET_SOURCE 0   // ByteAddressBuffer: the levels' RGBA8 texels, a word a texel, rows packed
#define BC7_SET_BLOCKS 1   // RWByteAddressBuffer: the blocks, 16 bytes each, rows of blocks packed
#define BC7_SET_COUNT 2

#define BC7_GROUP_SIZE 64      // blocks a thread group
#define BC7_ROOT_WORDS 7       // the root constants: heap base, width, height, source word, destination byte, blocks wide, block count
