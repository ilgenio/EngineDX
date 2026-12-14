#pragma once

#include "RenderTargetDesc.h"
#include "ShaderDescriptors.h"
#include "DepthStencilDesc.h"

// GBuffer: Manages the deferred-rendering geometry buffers (G-buffer).
// Holds albedo, normal/metallic/roughness and depth resources and
// provides resize/transition/render-target binding helpers.
class GBuffer
{
public:

    enum EBuffers
    {
        BUFFER_ALBEDO = 0,
        BUFFER_NORMAL_METALLIC_ROUGHNESS,
        BUFFER_EMISSIVE_AO, 
        BUFFER_VELOCITY,
        BUFFER_DEPTH,
        BUFFER_COUNT = BUFFER_DEPTH
    };

private:

    ComPtr<ID3D12Resource> textures[BUFFER_COUNT];
    ComPtr<ID3D12Resource> depthTexture;
    
    RenderTargetDesc rtvDesc[BUFFER_COUNT];
    ShaderDescriptors  srvDesc;
    DepthStencilDesc dsvDesc;

    static const DXGI_FORMAT gBufferFormats[BUFFER_COUNT];
    static const char* gBufferNames[BUFFER_COUNT];
    static const DXGI_FORMAT depthFormat;

    UINT width  = 0;
    UINT height = 0;

public:

    GBuffer();
    ~GBuffer();

    bool isValid() const { return width > 0 || height > 0;  }
    void resize(UINT width, UINT height);

    void beginRender(ID3D12GraphicsCommandList* cmdList)
    {
        transitionToRTV(cmdList);
        setRenderTarget(cmdList);
    }

    void endRender(ID3D12GraphicsCommandList* cmdList)
    {
        transitionToSRV(cmdList);
    }

    void transitionDepthToSRV(ID3D12GraphicsCommandList* cmdList);
    void transitionDepthToDSV(ID3D12GraphicsCommandList* cmdList);

    UINT getWidth() const { return width;  }
    UINT getHeight() const { return height;  }

    const ShaderDescriptors& getSrvTableDesc() const { return srvDesc;  }
    const RenderTargetDesc& getRtvDesc(EBuffers buffer) const { return rtvDesc[int(buffer)]; }
    const DepthStencilDesc& getDsvDesc() const { return dsvDesc; }

    static const DXGI_FORMAT getRTFormat(UINT index) { return gBufferFormats[index];  }
    static UINT getRTFormatCount() { return UINT(BUFFER_COUNT);  }
    static DXGI_FORMAT getDepthFormat() { return depthFormat;  }

    ID3D12Resource* getTexture(EBuffers buffer) const { return textures[int(buffer)].Get(); }

private:

    void transitionToRTV(ID3D12GraphicsCommandList* cmdList);
    void transitionToSRV(ID3D12GraphicsCommandList* cmdList);
    void setRenderTarget(ID3D12GraphicsCommandList* cmdList);
};

