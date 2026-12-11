#include "Renderer3D.h"
#include <d3dcompiler.h>
#include <cmath>
#include <stdexcept>
#include <algorithm>

using namespace DirectX;

namespace CoreEngine {

static const char* s_shaderSource = R"(
struct VSInput {
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float4 color    : COLOR;
};

struct PSInput {
    float4 position : SV_POSITION;
    float3 worldPos : POSITION0;
    float3 normal   : NORMAL;
    float4 color    : COLOR;
};

cbuffer SceneCB : register(b0) {
    float4x4 g_WorldViewProj;
    float4   g_LightDir;     // xyz = direction, w = intensity
    float4   g_LightColor;   // rgb = light color
    float4   g_AmbientColor; // rgb = ambient
    float4   g_CameraPos;    // xyz = camera pos
    float    g_Time;
    float    g_GlowIntensity;
    float2   g_Padding;
};

PSInput VSMain(VSInput input) {
    PSInput output;
    output.position = mul(float4(input.position, 1.0f), g_WorldViewProj);
    output.worldPos = input.position;
    output.normal   = input.normal;
    output.color    = input.color;
    return output;
}

float4 PSMain(PSInput input) : SV_TARGET {
    float3 N = normalize(input.normal);
    float3 L = normalize(-g_LightDir.xyz);
    float NdotL = max(dot(N, L), 0.0f);

    // Blinn-Phong Specular for metallic 3D character bevels
    float3 V = normalize(g_CameraPos.xyz - input.worldPos);
    float3 H = normalize(L + V);
    float NdotH = max(dot(N, H), 0.0f);
    float spec = pow(NdotH, 32.0f) * 0.35f;

    // Faint Holographic Rim & Aura Glow in the character's exact color
    float rim = 1.0f - saturate(dot(N, V));
    float rimGlow = pow(rim, 2.5f) * 0.70f;
    float pulse = 0.88f + 0.12f * sin(g_Time * 2.8f + input.worldPos.x * 0.45f);
    float3 glow = input.color.rgb * (0.28f + rimGlow) * pulse * g_GlowIntensity;

    // Direct + Ambient + Character Color Glow
    float3 diffuse = g_LightColor.rgb * (NdotL * g_LightDir.w);
    float3 ambient = g_AmbientColor.rgb;
    float3 litColor = input.color.rgb * (ambient + diffuse) + float3(spec, spec, spec) + glow;

    return float4(saturate(litColor), input.color.a);
}
)";

Renderer3D::Renderer3D()
    : m_hWnd(NULL)
    , m_width(800)
    , m_height(600)
    , m_visibleWidth(29.2f)
    , m_visibleHeight(21.9f)
    , m_device(nullptr)
    , m_commandQueue(nullptr)
    , m_swapChain(nullptr)
    , m_rtvHeap(nullptr)
    , m_dsvHeap(nullptr)
    , m_rtvDescriptorSize(0)
    , m_depthStencil(nullptr)
    , m_commandList(nullptr)
    , m_fence(nullptr)
    , m_fenceEvent(NULL)
    , m_fenceLastSignaledValue(0)
    , m_frameIndex(0)
    , m_rootSignature(nullptr)
    , m_pipelineState(nullptr)
    , m_vertexBuffer(nullptr)
    , m_indexBuffer(nullptr)
    , m_constantBuffer(nullptr)
    , m_cbMappedData(nullptr)
    , m_maxVertices(500000)
    , m_maxIndices(1000000)
    , m_cameraEye(0.0f, 0.0f, -23.5f)
    , m_cameraTarget(0.0f, 0.0f, 0.0f)
    , m_cameraDistance(23.5f)
    , m_cameraPitch(0.0f)
    , m_cameraYaw(0.0f)
    , m_fovDegrees(50.0f)
    , m_glowIntensity(1.0f)
    , m_gpuName("DirectX 12 GPU")
    , m_vramMB(0)
    , m_fps(60.0f)
    , m_frameCount(0)
    , m_fpsTimer(0.0f)
    , m_totalTime(0.0f)
{
    for (UINT i = 0; i < NUM_BACK_BUFFERS; ++i) {
        m_renderTargets[i] = nullptr;
        m_commandAllocators[i] = nullptr;
        m_fenceValues[i] = 0;
    }
    QueryPerformanceFrequency(&m_frequency);
    QueryPerformanceCounter(&m_lastTime);
}

Renderer3D::~Renderer3D() {
    Shutdown();
}

bool Renderer3D::Initialize(HWND hWnd, int width, int height) {
    m_hWnd = hWnd;
    m_width = width;
    m_height = height;

    if (!CreateDeviceAndSwapChain(hWnd)) return false;
    if (!CreateDepthStencil()) return false;
    if (!CreateRootSignatureAndPSO()) return false;
    if (!CreateDynamicBuffers()) return false;

    ResetCamera();
    UpdateVisibleExtents();
    return true;
}

void Renderer3D::Shutdown() {
    WaitForGpu();

    if (m_constantBuffer) {
        m_constantBuffer->Unmap(0, nullptr);
        m_constantBuffer->Release();
        m_constantBuffer = nullptr;
    }
    if (m_vertexBuffer) { m_vertexBuffer->Release(); m_vertexBuffer = nullptr; }
    if (m_indexBuffer) { m_indexBuffer->Release(); m_indexBuffer = nullptr; }
    if (m_pipelineState) { m_pipelineState->Release(); m_pipelineState = nullptr; }
    if (m_rootSignature) { m_rootSignature->Release(); m_rootSignature = nullptr; }
    if (m_depthStencil) { m_depthStencil->Release(); m_depthStencil = nullptr; }
    if (m_dsvHeap) { m_dsvHeap->Release(); m_dsvHeap = nullptr; }

    for (UINT i = 0; i < NUM_BACK_BUFFERS; ++i) {
        if (m_renderTargets[i]) { m_renderTargets[i]->Release(); m_renderTargets[i] = nullptr; }
        if (m_commandAllocators[i]) { m_commandAllocators[i]->Release(); m_commandAllocators[i] = nullptr; }
    }

    if (m_commandList) { m_commandList->Release(); m_commandList = nullptr; }
    if (m_commandQueue) { m_commandQueue->Release(); m_commandQueue = nullptr; }
    if (m_rtvHeap) { m_rtvHeap->Release(); m_rtvHeap = nullptr; }
    if (m_swapChain) {
        m_swapChain->SetFullscreenState(FALSE, nullptr);
        m_swapChain->Release();
        m_swapChain = nullptr;
    }
    if (m_fence) { m_fence->Release(); m_fence = nullptr; }
    if (m_fenceEvent) { CloseHandle(m_fenceEvent); m_fenceEvent = NULL; }
    if (m_device) { m_device->Release(); m_device = nullptr; }
}

void Renderer3D::UpdateVisibleExtents() {
    float aspect = (m_height > 0) ? (static_cast<float>(m_width) / static_cast<float>(m_height)) : 1.333f;
    m_visibleHeight = 2.0f * m_cameraDistance * tanf(XMConvertToRadians(m_fovDegrees * 0.5f));
    m_visibleWidth  = m_visibleHeight * aspect;
}

bool Renderer3D::CreateDeviceAndSwapChain(HWND hWnd) {
    IDXGIFactory4* pFactory = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&pFactory)))) return false;

    D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;

    // Find dedicated hardware adapter
    IDXGIAdapter1* pAdapter = nullptr;
    for (UINT i = 0; pFactory->EnumAdapters1(i, &pAdapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc;
        pAdapter->GetDesc1(&desc);
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
            pAdapter->Release();
            continue;
        }
        if (SUCCEEDED(D3D12CreateDevice(pAdapter, featureLevel, IID_PPV_ARGS(&m_device)))) {
            char name[128] = { 0 };
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof(name), nullptr, nullptr);
            m_gpuName = name;
            m_vramMB = static_cast<UINT>(desc.DedicatedVideoMemory / (1024 * 1024));
            pAdapter->Release();
            break;
        }
        pAdapter->Release();
    }

    // Fallback to default or WARP
    if (!m_device) {
        if (FAILED(D3D12CreateDevice(nullptr, featureLevel, IID_PPV_ARGS(&m_device)))) {
            IDXGIAdapter* pWarp = nullptr;
            if (SUCCEEDED(pFactory->EnumWarpAdapter(IID_PPV_ARGS(&pWarp)))) {
                D3D12CreateDevice(pWarp, featureLevel, IID_PPV_ARGS(&m_device));
                m_gpuName = "Microsoft WARP Rasterizer (D3D12)";
                pWarp->Release();
            }
        }
    }
    if (!m_device) { pFactory->Release(); return false; }

    // Command Queue
    D3D12_COMMAND_QUEUE_DESC queueDesc = {};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_commandQueue)))) {
        pFactory->Release();
        return false;
    }

    // SwapChain
    DXGI_SWAP_CHAIN_DESC1 scDesc = {};
    scDesc.BufferCount = NUM_BACK_BUFFERS;
    scDesc.Width = m_width;
    scDesc.Height = m_height;
    scDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    scDesc.SampleDesc.Count = 1;

    IDXGISwapChain1* sc1 = nullptr;
    if (FAILED(pFactory->CreateSwapChainForHwnd(m_commandQueue, hWnd, &scDesc, nullptr, nullptr, &sc1))) {
        pFactory->Release();
        return false;
    }
    if (FAILED(sc1->QueryInterface(IID_PPV_ARGS(&m_swapChain)))) {
        sc1->Release();
        pFactory->Release();
        return false;
    }
    sc1->Release();
    pFactory->MakeWindowAssociation(hWnd, DXGI_MWA_NO_ALT_ENTER);
    pFactory->Release();

    m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();

    // RTV Descriptor Heap
    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};
    rtvHeapDesc.NumDescriptors = NUM_BACK_BUFFERS;
    rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    if (FAILED(m_device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&m_rtvHeap)))) return false;
    m_rtvDescriptorSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    // Create RTV for each back buffer
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (UINT i = 0; i < NUM_BACK_BUFFERS; ++i) {
        if (FAILED(m_swapChain->GetBuffer(i, IID_PPV_ARGS(&m_renderTargets[i])))) return false;
        m_device->CreateRenderTargetView(m_renderTargets[i], nullptr, rtvHandle);
        rtvHandle.ptr += m_rtvDescriptorSize;
    }

    // Command Allocators
    for (UINT i = 0; i < NUM_BACK_BUFFERS; ++i) {
        if (FAILED(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_commandAllocators[i])))) return false;
    }

    // Command List
    if (FAILED(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_commandAllocators[m_frameIndex], nullptr, IID_PPV_ARGS(&m_commandList)))) return false;
    m_commandList->Close();

    // Fence & Event
    if (FAILED(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)))) return false;
    m_fenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    if (!m_fenceEvent) return false;

    return true;
}

bool Renderer3D::CreateDepthStencil() {
    D3D12_DESCRIPTOR_HEAP_DESC dsvHeapDesc = {};
    dsvHeapDesc.NumDescriptors = 1;
    dsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    if (FAILED(m_device->CreateDescriptorHeap(&dsvHeapDesc, IID_PPV_ARGS(&m_dsvHeap)))) return false;

    D3D12_RESOURCE_DESC depthDesc = {};
    depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    depthDesc.Width = m_width;
    depthDesc.Height = m_height;
    depthDesc.DepthOrArraySize = 1;
    depthDesc.MipLevels = 1;
    depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE depthClear = {};
    depthClear.Format = DXGI_FORMAT_D32_FLOAT;
    depthClear.DepthStencil.Depth = 1.0f;

    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

    if (FAILED(m_device->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &depthDesc,
        D3D12_RESOURCE_STATE_DEPTH_WRITE,
        &depthClear,
        IID_PPV_ARGS(&m_depthStencil)
    ))) return false;

    m_device->CreateDepthStencilView(m_depthStencil, nullptr, m_dsvHeap->GetCPUDescriptorHandleForHeapStart());
    return true;
}

bool Renderer3D::CreateRootSignatureAndPSO() {
    D3D12_ROOT_PARAMETER rootParam = {};
    rootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParam.Descriptor.ShaderRegister = 0;
    rootParam.Descriptor.RegisterSpace = 0;
    rootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC rootSigDesc = {};
    rootSigDesc.NumParameters = 1;
    rootSigDesc.pParameters = &rootParam;
    rootSigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ID3DBlob* signature = nullptr;
    ID3DBlob* error = nullptr;
    if (FAILED(D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &error))) {
        if (error) error->Release();
        return false;
    }
    if (FAILED(m_device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&m_rootSignature)))) {
        signature->Release();
        return false;
    }
    signature->Release();

    // Compile Shaders
    ID3DBlob* vsBlob = nullptr;
    ID3DBlob* psBlob = nullptr;
    UINT compileFlags = 0;

    if (FAILED(D3DCompile(s_shaderSource, strlen(s_shaderSource), nullptr, nullptr, nullptr, "VSMain", "vs_5_0", compileFlags, 0, &vsBlob, &error))) {
        if (error) error->Release();
        return false;
    }
    if (FAILED(D3DCompile(s_shaderSource, strlen(s_shaderSource), nullptr, nullptr, nullptr, "PSMain", "ps_5_0", compileFlags, 0, &psBlob, &error))) {
        if (error) error->Release();
        vsBlob->Release();
        return false;
    }

    // Input Layout
    D3D12_INPUT_ELEMENT_DESC inputElementDescs[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
    };

    // PSO Description
    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.InputLayout = { inputElementDescs, _countof(inputElementDescs) };
    psoDesc.pRootSignature = m_rootSignature;
    psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
    psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

    psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
    psoDesc.RasterizerState.FrontCounterClockwise = FALSE;
    psoDesc.RasterizerState.DepthClipEnable = TRUE;

    // Standard Alpha Blending
    psoDesc.BlendState.RenderTarget[0].BlendEnable = TRUE;
    psoDesc.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
    psoDesc.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    psoDesc.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
    psoDesc.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
    psoDesc.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO;
    psoDesc.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
    psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    psoDesc.DepthStencilState.DepthEnable = TRUE;
    psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    psoDesc.DepthStencilState.StencilEnable = FALSE;
    psoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;

    psoDesc.SampleMask = UINT_MAX;
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    psoDesc.NumRenderTargets = 1;
    psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    psoDesc.SampleDesc.Count = 1;

    HRESULT hr = m_device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_pipelineState));
    vsBlob->Release();
    psBlob->Release();

    return SUCCEEDED(hr);
}

bool Renderer3D::CreateDynamicBuffers() {
    D3D12_HEAP_PROPERTIES uploadHeap = {};
    uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;

    // Vertex Buffer
    UINT vbSize = m_maxVertices * sizeof(Vertex3D);
    D3D12_RESOURCE_DESC vbDesc = {};
    vbDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    vbDesc.Width = vbSize;
    vbDesc.Height = 1;
    vbDesc.DepthOrArraySize = 1;
    vbDesc.MipLevels = 1;
    vbDesc.SampleDesc.Count = 1;
    vbDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    if (FAILED(m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &vbDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_vertexBuffer)))) return false;
    m_vertexBufferView.BufferLocation = m_vertexBuffer->GetGPUVirtualAddress();
    m_vertexBufferView.StrideInBytes = sizeof(Vertex3D);
    m_vertexBufferView.SizeInBytes = vbSize;

    // Index Buffer
    UINT ibSize = m_maxIndices * sizeof(uint32_t);
    D3D12_RESOURCE_DESC ibDesc = vbDesc;
    ibDesc.Width = ibSize;

    if (FAILED(m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &ibDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_indexBuffer)))) return false;
    m_indexBufferView.BufferLocation = m_indexBuffer->GetGPUVirtualAddress();
    m_indexBufferView.Format = DXGI_FORMAT_R32_UINT;
    m_indexBufferView.SizeInBytes = ibSize;

    // Constant Buffer (aligned to 256 bytes)
    UINT cbSize = (sizeof(SceneConstantBuffer) + 255) & ~255;
    D3D12_RESOURCE_DESC cbDesc = vbDesc;
    cbDesc.Width = cbSize;

    if (FAILED(m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &cbDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_constantBuffer)))) return false;

    D3D12_RANGE readRange = { 0, 0 };
    if (FAILED(m_constantBuffer->Map(0, &readRange, reinterpret_cast<void**>(&m_cbMappedData)))) return false;

    return true;
}

bool Renderer3D::Resize(int width, int height) {
    if (width <= 0 || height <= 0) return false;
    if (m_width == width && m_height == height) return true;

    // 1. Conflict Prevention: Flush GPU work completely before touching buffers
    WaitForGpu();

    m_width = width;
    m_height = height;

    // 2. Release backbuffer render targets
    for (UINT i = 0; i < NUM_BACK_BUFFERS; ++i) {
        if (m_renderTargets[i]) {
            m_renderTargets[i]->Release();
            m_renderTargets[i] = nullptr;
        }
    }

    // 3. Release depth stencil buffer
    if (m_depthStencil) {
        m_depthStencil->Release();
        m_depthStencil = nullptr;
    }
    if (m_dsvHeap) {
        m_dsvHeap->Release();
        m_dsvHeap = nullptr;
    }

    // 4. Resize swapchain buffers preserving swapchain descriptor flags
    DXGI_SWAP_CHAIN_DESC1 desc = {};
    m_swapChain->GetDesc1(&desc);
    HRESULT hr = m_swapChain->ResizeBuffers(NUM_BACK_BUFFERS, m_width, m_height, desc.Format, desc.Flags);
    if (FAILED(hr)) {
        return false;
    }

    m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();

    // 5. Recreate RTVs
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (UINT i = 0; i < NUM_BACK_BUFFERS; ++i) {
        if (FAILED(m_swapChain->GetBuffer(i, IID_PPV_ARGS(&m_renderTargets[i])))) return false;
        m_device->CreateRenderTargetView(m_renderTargets[i], nullptr, rtvHandle);
        rtvHandle.ptr += m_rtvDescriptorSize;
    }

    // 6. Recreate Depth Stencil with new dimensions
    if (!CreateDepthStencil()) return false;

    // 7. Update 3D world frustum extents for text layout
    UpdateVisibleExtents();
    return true;
}

void Renderer3D::SetCamera(const XMFLOAT3& eye, const XMFLOAT3& target, float fovDegrees) {
    m_cameraEye = eye;
    m_cameraTarget = target;
    m_fovDegrees = fovDegrees;
    UpdateVisibleExtents();
}

void Renderer3D::UpdateCameraOrbit(float deltaPitch, float deltaYaw, float deltaDistance) {
    m_cameraPitch += deltaPitch;
    m_cameraYaw += deltaYaw;
    m_cameraDistance += deltaDistance;

    // Clamp pitch and distance
    m_cameraPitch = std::clamp(m_cameraPitch, -DirectX::XM_PIDIV2 * 0.7f, DirectX::XM_PIDIV2 * 0.7f);
    m_cameraDistance = std::clamp(m_cameraDistance, 10.0f, 60.0f);

    float cosP = cosf(m_cameraPitch);
    float sinP = sinf(m_cameraPitch);
    float cosY = cosf(m_cameraYaw);
    float sinY = sinf(m_cameraYaw);

    m_cameraEye.x = m_cameraTarget.x + m_cameraDistance * sinY * cosP;
    m_cameraEye.y = m_cameraTarget.y + m_cameraDistance * sinP;
    m_cameraEye.z = m_cameraTarget.z - m_cameraDistance * cosY * cosP;

    UpdateVisibleExtents();
}

void Renderer3D::ResetCamera() {
    m_cameraDistance = 23.5f;
    m_cameraPitch = 0.04f;
    m_cameraYaw = 0.0f;
    m_cameraTarget = XMFLOAT3(0.0f, 0.0f, 0.0f);
    UpdateCameraOrbit(0.0f, 0.0f, 0.0f);
}

void Renderer3D::BeginFrame() {
    LARGE_INTEGER currentTime;
    QueryPerformanceCounter(&currentTime);
    float dt = static_cast<float>(currentTime.QuadPart - m_lastTime.QuadPart) / m_frequency.QuadPart;
    m_lastTime = currentTime;
    m_totalTime += dt;
    m_frameCount++;
    m_fpsTimer += dt;
    if (m_fpsTimer >= 0.5f) {
        m_fps = m_frameCount / m_fpsTimer;
        m_frameCount = 0;
        m_fpsTimer = 0.0f;
    }

    m_commandAllocators[m_frameIndex]->Reset();
    m_commandList->Reset(m_commandAllocators[m_frameIndex], m_pipelineState);

    // Transition backbuffer to RENDER_TARGET
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = m_renderTargets[m_frameIndex];
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    m_commandList->ResourceBarrier(1, &barrier);

    // Viewport and Scissor
    D3D12_VIEWPORT viewport = { 0.0f, 0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, 1.0f };
    D3D12_RECT scissorRect = { 0, 0, m_width, m_height };
    m_commandList->RSSetViewports(1, &viewport);
    m_commandList->RSSetScissorRects(1, &scissorRect);

    // Clear render target to pure black (RGBA: 0, 0, 0, 1) and clear depth
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    rtvHandle.ptr += m_frameIndex * m_rtvDescriptorSize;
    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();

    const float clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f }; // Pure Black
    m_commandList->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
    m_commandList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

    m_commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, &dsvHandle);

    // Update Constant Buffer
    XMMATRIX world = XMMatrixIdentity();
    XMVECTOR eye = XMLoadFloat3(&m_cameraEye);
    XMVECTOR target = XMLoadFloat3(&m_cameraTarget);
    XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    XMMATRIX view = XMMatrixLookAtLH(eye, target, up);

    float aspect = (m_height > 0) ? (static_cast<float>(m_width) / static_cast<float>(m_height)) : 1.333f;
    XMMATRIX proj = XMMatrixPerspectiveFovLH(XMConvertToRadians(m_fovDegrees), aspect, 0.1f, 200.0f);
    XMMATRIX wvp = XMMatrixMultiply(XMMatrixMultiply(world, view), proj);

    XMStoreFloat4x4(&m_cbMappedData->WorldViewProj, XMMatrixTranspose(wvp));
    m_cbMappedData->LightDir = XMFLOAT4(-0.45f, -0.75f, 0.55f, 1.0f);
    m_cbMappedData->LightColor = XMFLOAT4(0.88f, 0.88f, 0.92f, 1.0f);
    m_cbMappedData->AmbientColor = XMFLOAT4(0.35f, 0.35f, 0.38f, 1.0f);
    m_cbMappedData->CameraPos = XMFLOAT4(m_cameraEye.x, m_cameraEye.y, m_cameraEye.z, 1.0f);
    m_cbMappedData->Time = m_totalTime;
    m_cbMappedData->GlowIntensity = m_glowIntensity;
}

void Renderer3D::RenderMesh(const MeshData3D& mesh) {
    if (mesh.vertices.empty() || mesh.indices.empty()) return;

    UINT numVertices = static_cast<UINT>(std::min<size_t>(mesh.vertices.size(), m_maxVertices));
    UINT numIndices = static_cast<UINT>(std::min<size_t>(mesh.indices.size(), m_maxIndices));

    void* pVbData = nullptr;
    D3D12_RANGE readRange = { 0, 0 };
    if (SUCCEEDED(m_vertexBuffer->Map(0, &readRange, &pVbData))) {
        memcpy(pVbData, mesh.vertices.data(), numVertices * sizeof(Vertex3D));
        m_vertexBuffer->Unmap(0, nullptr);
    }

    void* pIbData = nullptr;
    if (SUCCEEDED(m_indexBuffer->Map(0, &readRange, &pIbData))) {
        memcpy(pIbData, mesh.indices.data(), numIndices * sizeof(uint32_t));
        m_indexBuffer->Unmap(0, nullptr);
    }

    m_commandList->SetGraphicsRootSignature(m_rootSignature);
    m_commandList->SetPipelineState(m_pipelineState);
    m_commandList->SetGraphicsRootConstantBufferView(0, m_constantBuffer->GetGPUVirtualAddress());

    m_commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_commandList->IASetVertexBuffers(0, 1, &m_vertexBufferView);
    m_commandList->IASetIndexBuffer(&m_indexBufferView);

    m_commandList->DrawIndexedInstanced(numIndices, 1, 0, 0, 0);
}

void Renderer3D::EndFrame() {
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = m_renderTargets[m_frameIndex];
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    m_commandList->ResourceBarrier(1, &barrier);

    m_commandList->Close();

    ID3D12CommandList* ppCommandLists[] = { m_commandList };
    m_commandQueue->ExecuteCommandLists(_countof(ppCommandLists), ppCommandLists);

    m_swapChain->Present(1, 0);

    MoveToNextFrame();
}

void Renderer3D::MoveToNextFrame() {
    m_fenceLastSignaledValue++;
    m_commandQueue->Signal(m_fence, m_fenceLastSignaledValue);
    m_fenceValues[m_frameIndex] = m_fenceLastSignaledValue;

    m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();

    if (m_fence->GetCompletedValue() < m_fenceValues[m_frameIndex]) {
        m_fence->SetEventOnCompletion(m_fenceValues[m_frameIndex], m_fenceEvent);
        WaitForSingleObject(m_fenceEvent, INFINITE);
    }
}

void Renderer3D::WaitForGpu() {
    if (!m_commandQueue || !m_fence || !m_fenceEvent) return;
    m_fenceLastSignaledValue++;
    m_commandQueue->Signal(m_fence, m_fenceLastSignaledValue);
    m_fence->SetEventOnCompletion(m_fenceLastSignaledValue, m_fenceEvent);
    WaitForSingleObject(m_fenceEvent, INFINITE);
}

} // namespace CoreEngine
