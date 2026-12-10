// A depth ramp for the depth of field's GPU test (tests/render/post_test.cpp, `checkFoldedDepthOfField`): one triangle over the target whose pixel at (x, y) writes the depth gA * x + gB * y + gC (pixel
// centres), so that the depth crosses the bands' edges inside the grid's cells. Test only; no colour target.
cbuffer Root : register(b0) {
    float gA;
    float gB;
    float gC;
    float gUnused;
};

float4 main_vs(uint id : SV_VertexID) : SV_Position
{
    const float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}

float main_ps(float4 position : SV_Position) : SV_Depth
{
    return saturate(gA * position.x + gB * position.y + gC);
}
