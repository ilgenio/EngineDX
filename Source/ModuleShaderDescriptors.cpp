#include "Globals.h"

#include "ModuleShaderDescriptors.h"

#include "Application.h"
#include "ModuleD3D12.h"

#include "ShaderDescriptors.h"

ModuleShaderDescriptors::ModuleShaderDescriptors()
{
}

ModuleShaderDescriptors::~ModuleShaderDescriptors()
{
    for (size_t i = 0; i < deferredFreeCount; ++i)
    {
        DeferredFree& df = deferredFrees[i];
        handles.freeHandle(df.handle);
    }

    deferredFreeCount = 0;

    _ASSERTE(handles.getFreeCount() == handles.getSize());
}

bool ModuleShaderDescriptors::init()
{
    ModuleD3D12* d3d12 = app->getD3D12();
    ID3D12Device2* device = d3d12->getDevice();

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.NumDescriptors = NUM_DESCRIPTORS * DESCRIPTORS_PER_TABLE;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;

    device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap));

    heap->SetName(L"Shader Descriptors Heap");

    descriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    gpuStart = heap->GetGPUDescriptorHandleForHeapStart();
    cpuStart = heap->GetCPUDescriptorHandleForHeapStart();

    return true;
}

void ModuleShaderDescriptors::preRender()
{
    UINT completedFrame = app->getD3D12()->getLastCompletedFrame();

    for (size_t i = 0; i < deferredFreeCount; )
    {
        DeferredFree& df = deferredFrees[i];
        if (completedFrame >= df.frame)
        {
            handles.freeHandle(df.handle);
            deferredFreeCount--;
            deferredFrees[i] = deferredFrees[deferredFreeCount];
        }
        else
        {
            ++i;
        }
    }
}

ShaderDescriptors ModuleShaderDescriptors::allocTable()
{
    UINT handle = alloc();

    _ASSERTE(handles.validHandle(handle));

    return ShaderDescriptors(handle, &refCounts[indexFromHandle(handle)]);
}

void ModuleShaderDescriptors::deferRelease(UINT handle)
{
    if (handle)
    {
        UINT currentFrame = app->getD3D12()->getCurrentFrame();

        _ASSERT_EXPR(handles.validHandle(handle), L"Invalid handle");

        auto findDeferred = [&](UINT handle) -> UINT {
            UINT i = 0;
            for (; i < deferredFreeCount; ++i)
            {
                if (deferredFrees[i].handle == handle)
                break;
            }

            return i;
        };

        _ASSERT_EXPR(findDeferred(handle) == deferredFreeCount, L"Handle already deferred for release");
        _ASSERT_EXPR(deferredFreeCount < NUM_DESCRIPTORS, L"Deferred free array is full");

        deferredFrees[deferredFreeCount++] = { currentFrame, handle};
    }
}
