#pragma once

class ShaderDescriptors
{
    UINT  handle = 0;
    UINT* refCount = nullptr;

public:

    ShaderDescriptors() = default;
    ShaderDescriptors(UINT handle, UINT* refCount) : handle(handle), refCount(refCount) { addRef(); }
    ShaderDescriptors(const ShaderDescriptors& other) : handle(other.handle), refCount(other.refCount) { addRef(); }
    ShaderDescriptors(ShaderDescriptors&& other) noexcept : handle(other.handle), refCount(other.refCount) { other.handle = 0; other.refCount = nullptr; }
    ~ShaderDescriptors() { release(); }

    ShaderDescriptors& operator=(const ShaderDescriptors& other);
    ShaderDescriptors& operator=(ShaderDescriptors&& other);

    operator bool() const;

    UINT getNumDescriptors() const;

    void createCBV(ID3D12Resource* resource, UINT8 slot = 0);
    void createTextureSRV(ID3D12Resource* resource, UINT8 slot = 0);
    void createTextureUAV(ID3D12Resource* resource, UINT8 slot = 0);
    void createTexture2DSRV(ID3D12Resource* resource, DXGI_FORMAT format, UINT8 slot = 0);
    void createTexture2DSRV(ID3D12Resource* resource, UINT arraySlice, UINT mipSlice, UINT8 slot = 0);
    void createCubeTextureSRV(ID3D12Resource* resource, UINT8 slot = 0);
    void createNullTexture2DSRV(UINT8 slot = 0);

    D3D12_GPU_DESCRIPTOR_HANDLE getGPUHandle(UINT8 slot = 0) const;
    D3D12_CPU_DESCRIPTOR_HANDLE getCPUHandle(UINT8 slot = 0) const;

    void reset() { release(); }

private:
    void release();
    void addRef();
};
