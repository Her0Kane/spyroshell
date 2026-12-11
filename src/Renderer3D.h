#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <DirectXMath.h>
#include <string>
#include <memory>
#include "Font3D.h"

namespace CoreEngine {

struct SceneConstantBuffer {
    DirectX::XMFLOAT4X4 WorldViewProj;
    DirectX::XMFLOAT4   LightDir;     // xyz = direction, w = intensity
    DirectX::XMFLOAT4   LightColor;   // rgb = color
    DirectX::XMFLOAT4   AmbientColor; // rgb = ambient
    DirectX::XMFLOAT4   CameraPos;    // xyz = camera world pos
    float               Time;         // elapsed time in seconds
    float               GlowIntensity;// character rim/aura glow intensity
    float               Padding[2];
};

class Renderer3D {
public:
    Renderer3D();
    ~Renderer3D();

    bool Initialize(HWND hWnd, int width, int height);
    void Shutdown();

    // Conflict-safe resize handler
    bool Resize(int width, int height);

    void BeginFrame();
    void RenderMesh(const MeshData3D& mesh);
    void EndFrame();

    // Camera control
    void SetCamera(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target, float fovDegrees = 50.0f);
    void UpdateCameraOrbit(float deltaPitch, float deltaYaw, float deltaDistance);
    void ResetCamera();

    // Visuals & Glow
    void SetGlowIntensity(float intensity) { m_glowIntensity = intensity; }
    float GetGlowIntensity() const { return m_glowIntensity; }
    float GetTotalTime() const { return m_totalTime; }

    // World extents at the text plane (Z = 0)
    float GetVisibleWidth() const { return m_visibleWidth; }
    float GetVisibleHeight() const { return m_visibleHeight; }

    // Hardware Info
    const std::string& GetGpuName() const { return m_gpuName; }
    UINT GetVramMB() const { return m_vramMB; }
    float GetFps() const { return m_fps; }

    int GetWidth() const { return m_width; }
    int GetHeight() const { return m_height; }

private:
    static const UINT NUM_BACK_BUFFERS = 3;

    HWND m_hWnd;
    int m_width;
    int m_height;

    // Visible bounds at text plane (Z = 0)
    float m_visibleWidth;
    float m_visibleHeight;

    // Direct3D 12 Core Objects
    ID3D12Device*              m_device;
    ID3D12CommandQueue*        m_commandQueue;
    IDXGISwapChain3*           m_swapChain;
    ID3D12DescriptorHeap*      m_rtvHeap;
    ID3D12DescriptorHeap*      m_dsvHeap;
    UINT                       m_rtvDescriptorSize;

    ID3D12Resource*            m_renderTargets[NUM_BACK_BUFFERS];
    ID3D12Resource*            m_depthStencil;
    ID3D12CommandAllocator*    m_commandAllocators[NUM_BACK_BUFFERS];
    ID3D12GraphicsCommandList* m_commandList;

    // Synchronization
    ID3D12Fence*               m_fence;
    HANDLE                     m_fenceEvent;
    UINT64                     m_fenceValues[NUM_BACK_BUFFERS];
    UINT64                     m_fenceLastSignaledValue;
    UINT                       m_frameIndex;

    // 3D Pipeline
    ID3D12RootSignature*       m_rootSignature;
    ID3D12PipelineState*       m_pipelineState;

    // Dynamic Geometry Buffers
    ID3D12Resource*            m_vertexBuffer;
    ID3D12Resource*            m_indexBuffer;
    ID3D12Resource*            m_constantBuffer;
    SceneConstantBuffer*       m_cbMappedData;
    D3D12_VERTEX_BUFFER_VIEW   m_vertexBufferView;
    D3D12_INDEX_BUFFER_VIEW    m_indexBufferView;

    UINT                       m_maxVertices;
    UINT                       m_maxIndices;

    // Camera
    DirectX::XMFLOAT3          m_cameraEye;
    DirectX::XMFLOAT3          m_cameraTarget;
    float                      m_cameraDistance;
    float                      m_cameraPitch;
    float                      m_cameraYaw;
    float                      m_fovDegrees;

    // Diagnostics, Glow & Timing
    float                      m_glowIntensity;
    std::string                m_gpuName;
    UINT                       m_vramMB;
    float                      m_fps;
    UINT                       m_frameCount;
    float                      m_fpsTimer;
    LARGE_INTEGER              m_lastTime;
    LARGE_INTEGER              m_frequency;
    float                      m_totalTime;

    bool CreateDeviceAndSwapChain(HWND hWnd);
    bool CreateDepthStencil();
    bool CreateRootSignatureAndPSO();
    bool CreateDynamicBuffers();
    void UpdateVisibleExtents();
    void WaitForGpu();
    void MoveToNextFrame();
};

} // namespace CoreEngine
