#pragma once

#include "ShaderDescriptors.h"

struct RenderData;

class TAAPass
{
    enum RootParameters
    {
        ROOT_TAA_CONSTANTS = 0,
        ROOT_TAA_CURRENT_COLOR,
        ROOT_TAA_PREV_COLOR,
        ROOT_TAA_DEPTH,
        ROOT_TAA_VELOCITY,
        ROOT_TAA_RESULT,
        ROOT_TAA_SAMPLERS,

        NUM_ROOT_PARAMETERS_TAA
    };

    struct TAAConstants
    {
        Matrix proj;
        Matrix invView;
        Matrix prevViewProj;

        float jitterX;
        float jitterY;

        UINT width;
        UINT height;

        UINT prevWidth;
        UINT prevHeight;

        UINT pad[2]; // Padding to ensure 16-byte alignment
    };

    enum DescriptorSlots
    {
        TAA0_OUT_SRV = 0,
        TAA0_OUT_UAV = 1,
        TAA1_OUT_SRV = 2,
        TAA1_OUT_UAV = 3,
    };

    ComPtr<ID3D12PipelineState> pso;
    ComPtr<ID3D12RootSignature> rootSignature;

    ComPtr<ID3D12Resource> taaResult[2];
    ShaderDescriptors shaderDescriptors;
    
    UINT width = 0;
    UINT height = 0;
    UINT currentResult = 0;

public:
    TAAPass();
    ~TAAPass();
    
    void render(ID3D12GraphicsCommandList* commandList, const RenderData& renderData, D3D12_GPU_DESCRIPTOR_HANDLE currentFrame);
    void resize(UINT width, UINT height);

    D3D12_GPU_DESCRIPTOR_HANDLE getSrvHandle() const { return shaderDescriptors.getGPUHandle(currentResult*2); }


private:
    bool createRootSignature();
    bool createPSO();
};