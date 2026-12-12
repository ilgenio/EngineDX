#pragma once

#include "Module.h"

#include <dxgi1_6.h>
#include <cstdint>
#include <chrono>

//-----------------------------------------------------------------------------
// ModuleD3D12 manages the Direct3D 12 graphics device and swap chain.
// It handles device creation, resource management, rendering synchronization,
// window resizing, and fullscreen toggling. Provides access to core D3D12
// objects.
//-----------------------------------------------------------------------------
class ModuleD3D12 : public Module
{   

private:

    HWND                                hWnd = NULL ;
    ComPtr<IDXGIFactory6>               factory;
    ComPtr<IDXGIAdapter4>               adapter;
    ComPtr<ID3D12Device5>               device;

    ComPtr<IDXGISwapChain4>             swapChain;
    ComPtr<ID3D12DescriptorHeap>        rtDescriptorHeap;
    ComPtr<ID3D12Resource>              backBuffers[FRAMES_IN_FLIGHT];
    ComPtr<ID3D12DescriptorHeap>        dsDescriptorHeap;
    ComPtr<ID3D12Resource>              depthStencilBuffer;

    ComPtr<ID3D12CommandAllocator>      commandAllocators[FRAMES_IN_FLIGHT];
    ComPtr<ID3D12GraphicsCommandList4>  commandList;
    ComPtr<ID3D12CommandQueue>          drawCommandQueue;

    ComPtr<ID3D12Fence1>                drawFence;
    HANDLE                              drawEvent = NULL;
    unsigned                            drawFenceCounter = 0;
    unsigned                            drawFenceValues[FRAMES_IN_FLIGHT] = { 0, 0, 0 };

    unsigned                            frameValues[FRAMES_IN_FLIGHT] = { 0, 0, 0 };
    unsigned                            frameIndex = 0; 
    unsigned                            lastCompletedFrame = 0;

    bool                                allowTearing = false;
    bool                                vsync = false;
    bool                                supportsRT = false;
    unsigned                            currentBackBufferIdx = 0;

    unsigned                            windowWidth  = 0;
    unsigned                            windowHeight = 0;
    bool                                fullscreen  = false;
    RECT                                lastWindowRect;
    

public:

    ModuleD3D12(HWND hWnd);
    ~ModuleD3D12();

    bool                                init() override;
    bool                                cleanUp() override;

    void                                preRender() override;
    void                                postRender() override;

    void                                resize();
    void                                toogleFullscreen();
    void                                flush();

    HWND                                getHWnd()             { return hWnd; }
    IDXGISwapChain4*                    getSwapChain()        { return swapChain.Get();  }
    ID3D12Device5*                      getDevice()           { return device.Get(); }
    ID3D12GraphicsCommandList*          getCommandList()      { return commandList.Get(); }
    ID3D12CommandAllocator*             getCommandAllocator() { return commandAllocators[currentBackBufferIdx].Get(); }
    ID3D12Resource*                     getBackBuffer()       { return backBuffers[currentBackBufferIdx].Get(); }
    ID3D12CommandQueue*                 getDrawCommandQueue() { return drawCommandQueue.Get(); }

    unsigned                            getCurrentBackBufferIdx() const {return currentBackBufferIdx; }

    D3D12_CPU_DESCRIPTOR_HANDLE         getRenderTargetDescriptor();
    D3D12_CPU_DESCRIPTOR_HANDLE         getDepthStencilDescriptor();

    UINT                                signalDrawQueue();

    unsigned                            getCurrentFrame() const { return frameIndex; }
    unsigned                            getLastCompletedFrame() const { return lastCompletedFrame; }

    unsigned                            getWindowWidth() const { return windowWidth; }
    unsigned                            getWindowHeight() const { return windowHeight; }

    ID3D12GraphicsCommandList*          beginFrameRender();
    void                                setBackBufferRenderTarget(const Vector4& clearColor = Vector4(0.0f, 0.0f, 0.0f, 1.0f));
    void                                endFrameRender();

    void                                resetCommandList(ID3D12GraphicsCommandList* commandList);
    void                                executeCommandList(ID3D12GraphicsCommandList* commandList);
    ComPtr<ID3D12GraphicsCommandList>   createCommandList();

    ComPtr<ID3D12RootSignature>         createRootSignature(const CD3DX12_ROOT_SIGNATURE_DESC& desc);

    bool                               isVsyncEnabled() const { return vsync; } 
    void                               setVsyncEnabled(bool enabled) { vsync = enabled; }

private:
    void getWindowSize(unsigned& width, unsigned& height);
private:

    void enableDebugLayer();
    bool createFactory();
    bool createDevice(bool useWarp);
    bool setupInfoQueue();
    bool createDrawCommandQueue();
    bool createSwapChain();
    bool createRenderTargets();
    bool createDepthStencil();
    bool createCommandAllocator();
    bool createDrawFence();
};
