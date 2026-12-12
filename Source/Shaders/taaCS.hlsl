#include "common.hlsli"
#include "samplers.hlsli"

cbuffer Constants : register(b0)
{
    float4x4 projection;
    float4x4 invView;
    float4x4 prevViewProj;

    float2 jitter;

    uint width;
    uint height;

    uint prevWidth;
    uint prevHeight;
};

Texture2D<float4> currentColorTex : register(t0);
Texture2D<float4> prevColorTex : register(t1);
Texture2D<float> depth : register(t2);
Texture2D<float2> velocity : register(t3);

RWTexture2D<float4> taaResult : register(u0);

float2 reproject(float2 uv, float depth)
{
    float3 worldPos = reconstructWorldPosition(uv, depth, projection, invView);

    // Project world position into previous frame
    float4 prevClipPos = mul(float4(worldPos, 1.0), prevViewProj);
    prevClipPos /= prevClipPos.w; // Perspective divide

    // Convert to UV coordinates
    return ndcToUV(prevClipPos.xy);
}

[numthreads(8, 8, 1)]
void main(uint2 globalIdx : SV_DispatchThreadID)
{
    if(globalIdx.x >= width || globalIdx.y >= height)
    {
        return;
    }
    
    float currentDepth = depth[globalIdx].r;

    float2 uv = (float2(globalIdx) + float2(0.5, 0.5)) / float2(width, height);

    float2 prevUV = uv - velocity[globalIdx]; // Use velocity buffer for reprojection
    //float2 prevUV = reproject(uv, currentDepth);

    if(prevUV.x < 0.0 || prevUV.x > 1.0 || prevUV.y < 0.0 || prevUV.y > 1.0)
    {
        // Outside the previous frame's bounds, use current color
        taaResult[globalIdx] = currentColorTex[globalIdx];
        return;
    }

    float3 prevColor = prevColorTex.SampleLevel(bilinearClamp, prevUV, 0).rgb;
    float3 currentColor = currentColorTex[globalIdx].rgb;

    // colour clampling

    float3 minColor = float3(9999.0, 9999.0, 9999.0);
    float3 maxColor = float3(-9999.0, -9999.0, -9999.0);

    [unroll]
    for(int i = -1; i <= 1; ++i)
    {
        int offsetPosX = globalIdx.x + i;

        if(offsetPosX < 0 || offsetPosX >= width)
        {
            continue;
        }

        [unroll]
        for(int j = -1; j <= 1; ++j)
        {
            int offsetPosY = globalIdx.y + j;

            if(offsetPosY < 0 || offsetPosY >= height)
            {
                continue;
            }

            int2 offsetPos = int2(offsetPosX, offsetPosY);
            float3 sampleColor = currentColorTex[offsetPos].rgb;

            minColor = min(minColor, sampleColor);
            maxColor = max(maxColor, sampleColor);
        }
    }

    prevColor = clamp(prevColor, minColor, maxColor);

    // TODO: Depth/velocity rejection 

    // Blending factor, can be adjusted for more or less smoothing
    const float alpha = 0.15;

    taaResult[globalIdx] = float4(lerp(prevColor, currentColor, alpha), 1.0);
}