// The scene pass's first draw (render/execute/background_fill.h): one triangle over the picture that writes the frame's background colour to the scene colour.
cbuffer Root : register(b0) {
    float4 gColour;
};

float4 main_vs(uint id : SV_VertexID) : SV_Position
{
    const float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}

float4 main_ps(float4 position : SV_Position) : SV_Target0
{
    return gColour;
}
