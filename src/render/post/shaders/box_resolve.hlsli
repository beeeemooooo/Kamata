// (`boxResolveShown` takes the height the picture is shown at, for a picture kept whole and letterboxed on a narrow output: the HUD's layer, D202; `boxResolve` shows it at the output's height.)
// The box-filter resample of a picture drawn at a whole multiple of the game's 640 x 448 screen to an output of any size, shown 4:3 (a layer of width w is w / 480 of the output's height) and centred
// (render/hud_pass/scale/hud_scale.h says why a box filter; `boxTaps` repeats `hudBoxTaps`). Shared by the HUD's layer and the logo's picture: the includer defines BOX_MAX_TAPS (the taps along an
// axis, `kMaxBoxTaps`), BOX_LAYER_ROWS (the screen's rows, 448) and BOX_SHOWN_ROWS (the rows a 640-wide screen is shown as, 480) before including this file.
#ifndef BOX_RESOLVE_HLSLI
#define BOX_RESOLVE_HLSLI

struct BoxTaps {
    int first;
    uint count;
    float weight[BOX_MAX_TAPS];
};

BoxTaps boxTaps(float start, float length, float sourceSize)
{
    BoxTaps taps;
    taps.first = 0;
    taps.count = 0;
    [unroll] for (uint z = 0; z < BOX_MAX_TAPS; ++z) taps.weight[z] = 0.0;
    const float longest = BOX_MAX_TAPS - 1;
    if (length > longest) {
        start += (length - longest) * 0.5;
        length = longest;
    }
    const float low = start, high = start + length;
    const float from = max(low, 0.0), to = min(high, sourceSize);
    if (to <= from) return taps;
    taps.first = (int)floor(from);
    taps.count = (uint)((int)ceil(to) - taps.first);
    for (uint i = 0; i < taps.count; ++i) {
        const float pixel = (float)(taps.first + (int)i);
        taps.weight[i] = (min(high, pixel + 1.0) - max(low, pixel)) / length;
    }
    return taps;
}

// The width the picture is shown at: `shownHeight * layerWidth / 480`, except that any layer short of the output by under one unit is shown at the output's width, so that the edge
// columns are covered whole: a layer built for the output's aspect is whole units wide (853 for the 853.33 a 16:9 output asks for; at 1920 x 1080 it was 1919.25 pixels wide and the first and last columns showed
// 37 % of the picture under it), and the 640 picture of the game screen (and the logo's) on a near-4:3 output such as 1366 x 1024 is stretched to the full width too. `hudShownWidth` of hud_scale.cpp.
float hudShownWidth(float outputWidth, float shownHeight, float layerWidth)
{
    const float unit = shownHeight / BOX_SHOWN_ROWS;                         // one layer unit, in output pixels
    const float wide = layerWidth * unit;
    return (wide < outputWidth && outputWidth - wide < unit) ? outputWidth : wide;
}

// The output pixel at `position` (SV_Position) of an output `outputWidth` x `outputHeight`: the box average of `picture` (premultiplied as it was drawn; outside the shown width it counts as transparent).
// `shownHeight` is the height the picture is shown at, centred vertically (the output's own, or less for a layer that must be shown whole on an output narrower than 4:3: `hudShownHeight`).
float4 boxResolveShown(Texture2D<float4> picture, float2 position, float outputWidth, float outputHeight, float layerWidth, float shownHeight)
{
    float pictureWidth, pictureHeight;
    picture.GetDimensions(pictureWidth, pictureHeight);
    const float scale = pictureHeight / BOX_LAYER_ROWS;                      // k: the picture is the layer's grid times a whole number
    const float shownWidth = hudShownWidth(outputWidth, shownHeight, layerWidth);
    const float2 step = float2(layerWidth * scale / shownWidth, pictureHeight / shownHeight);   // picture pixels in one output pixel
    const float2 corner = position - 0.5;                                    // the output pixel's own corner
    const BoxTaps across = boxTaps((corner.x - (outputWidth - shownWidth) * 0.5) * step.x, step.x, layerWidth * scale);
    const BoxTaps down = boxTaps((corner.y - (outputHeight - shownHeight) * 0.5) * step.y, step.y, pictureHeight);
    float4 sum = 0.0;
    for (uint y = 0; y < down.count; ++y) {
        float4 row = 0.0;
        for (uint x = 0; x < across.count; ++x) row += across.weight[x] * picture.Load(int3(across.first + (int)x, down.first + (int)y, 0));
        sum += down.weight[y] * row;
    }
    return sum;
}

// The same resample with no array of weights (the HUD's resample, K13 performance round 4: the weights of an output pixel lived in a local array indexed by the loop, which a tile-based GPU keeps in
// memory). Each weight is worked out where it is used, by the same operations on the same values as `boxTaps`'s, and the sums run in the same order: the same colour. Only the HUD's lean resample uses it.
struct BoxRange {
    int first;
    uint count;
    float low, high, length;
};

BoxRange boxRange(float start, float length, float sourceSize)
{
    BoxRange r;
    r.first = 0;
    r.count = 0;
    const float longest = BOX_MAX_TAPS - 1;
    if (length > longest) {
        start += (length - longest) * 0.5;
        length = longest;
    }
    r.low = start;
    r.high = start + length;
    r.length = length;
    const float from = max(r.low, 0.0), to = min(r.high, sourceSize);
    if (to <= from) return r;
    r.first = (int)floor(from);
    r.count = (uint)((int)ceil(to) - r.first);
    return r;
}

float boxWeight(BoxRange r, uint i)
{
    const float pixel = (float)(r.first + (int)i);
    return (min(r.high, pixel + 1.0) - max(r.low, pixel)) / r.length;
}

float4 boxResolveShownLean(Texture2D<float4> picture, float2 position, float outputWidth, float outputHeight, float layerWidth, float shownHeight)
{
    float pictureWidth, pictureHeight;
    picture.GetDimensions(pictureWidth, pictureHeight);
    const float scale = pictureHeight / BOX_LAYER_ROWS;
    const float shownWidth = hudShownWidth(outputWidth, shownHeight, layerWidth);
    const float2 step = float2(layerWidth * scale / shownWidth, pictureHeight / shownHeight);
    const float2 corner = position - 0.5;
    const BoxRange across = boxRange((corner.x - (outputWidth - shownWidth) * 0.5) * step.x, step.x, layerWidth * scale);
    const BoxRange down = boxRange((corner.y - (outputHeight - shownHeight) * 0.5) * step.y, step.y, pictureHeight);
    float4 sum = 0.0;
    for (uint y = 0; y < down.count; ++y) {
        float4 row = 0.0;
        for (uint x = 0; x < across.count; ++x) row += boxWeight(across, x) * picture.Load(int3(across.first + (int)x, down.first + (int)y, 0));
        sum += boxWeight(down, y) * row;
    }
    return sum;
}

// The height the layer is shown at: the output's, except on an output narrower than the layer's own aspect (a 640 layer or the game's 640 x 448 picture on less than 4:3), where the whole layer is kept and shown at the output's width with bars
// above and below (D202). `hudShownHeight` of hud_scale.cpp; the tolerance (a quarter of a percent: under a layer pixel a side) keeps a layer built for the output's aspect and the game's own 597 x 448 at the whole height.
float hudShownHeight(float outputWidth, float outputHeight, float layerWidth)
{
    const float whole = outputWidth * BOX_SHOWN_ROWS / layerWidth;
    return whole < outputHeight * (1.0 - 1.0 / 256.0) ? whole : outputHeight;
}

// The picture shown at `hudShownHeight` (the output's own, or less on an output narrower than 4:3: letterboxed).
float4 boxResolve(Texture2D<float4> picture, float2 position, float outputWidth, float outputHeight, float layerWidth)
{
    return boxResolveShown(picture, position, outputWidth, outputHeight, layerWidth, hudShownHeight(outputWidth, outputHeight, layerWidth));
}

#endif
