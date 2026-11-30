// A screen fade (docs/behaviour/intro.md 7): the colour and alpha of the root constants, blended over the picture by the pipeline (source alpha over the inverse).
cbuffer Root : register(b0) {
    float4 gFade;   // red, green, blue, alpha
};

float4 main_ps(float4 position : SV_Position) : SV_Target0
{
    return gFade;
}
