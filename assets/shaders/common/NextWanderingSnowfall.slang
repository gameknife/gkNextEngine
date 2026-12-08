#ifndef GK_NEXT_WANDERING_SNOWFALL_SLANG
#define GK_NEXT_WANDERING_SNOWFALL_SLANG

struct SnowPushConstants
{
    uint64_t CameraAddress;
    float Time;
    float FrameSeconds;
    float4 ColorAndDepthExtent;
    float4 Weather; // strength, shutter scale, resolved color, reserved
    float4 TruckGround; // xyz origin at wheel bottoms, w enabled
    float4 TruckRotation;
    float4 WheelSpray; // strength, forward speed (m/s), avg wheel slip, brake light boost
};

[[vk::push_constant]] ConstantBuffer<SnowPushConstants> push;

struct SnowVertex
{
    float4 Position : SV_Position;
    [[vk::location(0)]] float2 Local : TEXCOORD0;
    [[vk::location(1)]] nointerpolation float4 Shape : TEXCOORD1;
    [[vk::location(2)]] nointerpolation float4 RadianceOpacity : COLOR0;
    [[vk::location(3)]] nointerpolation float ViewDepth : TEXCOORD2;
};

#endif
