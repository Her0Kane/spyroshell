#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <atomic>
#include <memory>

#include "Font3D.h"
#include "Renderer3D.h"
#include "Terminal3D.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "winmm.lib")

constexpr int WINDOW_WIDTH  = 800;
constexpr int WINDOW_HEIGHT = 600;

static CoreEngine::Renderer3D*   g_pRenderer   = nullptr;
static CoreEngine::FontCaster3D* g_pFontCaster = nullptr;
static CoreEngine::Terminal3D*   g_pTerminal   = nullptr;

// Thread-safe resize state
static std::atomic<bool> g_resizePending{ false };
static std::atomic<int>  g_newWidth{ 800 };
static std::atomic<int>  g_newHeight{ 600 };
static std::atomic<bool> g_isMinimized{ false };

// Mouse Drag State for 3D Camera Orbit
static bool  g_isRButtonDown = false;
static POINT g_lastMousePos  = { 0, 0 };

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CHAR:
        if (g_pTerminal) {
            g_pTerminal->OnChar(static_cast<wchar_t>(wParam));
        }
        return 0;

    case WM_KEYDOWN:
        if (wParam == 'R' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (g_pRenderer) g_pRenderer->ResetCamera();
            return 0;
        }
        if (wParam == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (g_pTerminal) g_pTerminal->OnKeyDown(VK_ESCAPE);
            return 0;
        }
        if (g_pTerminal) {
            g_pTerminal->OnKeyDown(wParam);
        }
        return 0;

    case WM_MOUSEWHEEL:
        if (g_pTerminal) {
            short delta = GET_WHEEL_DELTA_WPARAM(wParam);
            g_pTerminal->OnMouseWheel(delta);
        }
        return 0;

    case WM_RBUTTONDOWN:
        g_isRButtonDown = true;
        g_lastMousePos.x = GET_X_LPARAM(lParam);
        g_lastMousePos.y = GET_Y_LPARAM(lParam);
        SetCapture(hWnd);
        return 0;

    case WM_RBUTTONUP:
        g_isRButtonDown = false;
        ReleaseCapture();
        return 0;

    case WM_MBUTTONDOWN:
        if (g_pRenderer) {
            g_pRenderer->ResetCamera();
        }
        return 0;

    case WM_MOUSEMOVE:
        if (g_isRButtonDown && g_pRenderer) {
            int currentX = GET_X_LPARAM(lParam);
            int currentY = GET_Y_LPARAM(lParam);
            int dx = currentX - g_lastMousePos.x;
            int dy = currentY - g_lastMousePos.y;
            g_lastMousePos.x = currentX;
            g_lastMousePos.y = currentY;

            // Orbit camera in 3D (yaw & pitch)
            float deltaYaw   = dx * 0.005f;
            float deltaPitch = dy * 0.005f;
            g_pRenderer->UpdateCameraOrbit(deltaPitch, deltaYaw, 0.0f);
        }
        return 0;

    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) {
            g_isMinimized = true;
        } else {
            g_isMinimized = false;
            int newWidth  = LOWORD(lParam);
            int newHeight = HIWORD(lParam);
            if (newWidth > 0 && newHeight > 0) {
                g_newWidth = newWidth;
                g_newHeight = newHeight;
                g_resizePending = true; // Defer resize to render loop to prevent DirectX conflicts!
            }
        }
        return 0;

    case WM_CLOSE:
        PostQuitMessage(0);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    const wchar_t CLASS_NAME[] = L"CoreEngine3DWindowClass";

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); // Pure Black
    wc.lpszClassName = CLASS_NAME;

    if (!RegisterClassExW(&wc)) {
        MessageBoxA(NULL, "Failed to register window class.", "Error", MB_ICONERROR);
        return 1;
    }

    // Client bounds: exactly 800x600
    RECT rc = { 0, 0, WINDOW_WIDTH, WINDOW_HEIGHT };
    DWORD dwStyle = WS_OVERLAPPEDWINDOW;
    AdjustWindowRectEx(&rc, dwStyle, FALSE, 0);
    int winWidth  = rc.right - rc.left;
    int winHeight = rc.bottom - rc.top;

    int screenX = (GetSystemMetrics(SM_CXSCREEN) - winWidth) / 2;
    int screenY = (GetSystemMetrics(SM_CYSCREEN) - winHeight) / 2;

    HWND hWnd = CreateWindowExW(
        0,
        CLASS_NAME,
        L"core_engine",
        dwStyle,
        screenX, screenY,
        winWidth, winHeight,
        nullptr, nullptr, hInstance, nullptr
    );

    if (!hWnd) {
        MessageBoxA(NULL, "Failed to create main window.", "Error", MB_ICONERROR);
        return 1;
    }

    // Windows 11/10 Immersive Dark Mode for Titlebar
    BOOL useDarkMode = TRUE;
    DwmSetWindowAttribute(hWnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &useDarkMode, sizeof(useDarkMode));

    // Initialize 3D Font Caster
    CoreEngine::FontCaster3D fontCaster;
    if (!fontCaster.Initialize(0.25f)) {
        MessageBoxA(NULL, "Failed to initialize 3D Font Caster.", "Error", MB_ICONERROR);
        return 1;
    }
    g_pFontCaster = &fontCaster;

    // Initialize DirectX 12 3D Renderer
    CoreEngine::Renderer3D renderer;
    if (!renderer.Initialize(hWnd, WINDOW_WIDTH, WINDOW_HEIGHT)) {
        MessageBoxA(NULL, "Failed to initialize Direct3D 12 Device.", "Error", MB_ICONERROR);
        return 1;
    }
    g_pRenderer = &renderer;

    // Initialize 3D Terminal and background PowerShell process
    CoreEngine::Terminal3D terminal;
    if (!terminal.Initialize(renderer.GetVisibleWidth(), renderer.GetVisibleHeight())) {
        MessageBoxA(NULL, "Failed to initialize 3D Terminal.", "Error", MB_ICONERROR);
        return 1;
    }
    g_pTerminal = &terminal;

    // Apply glow intensity configured in config.ini
    renderer.SetGlowIntensity(terminal.GetAudio().GetConfig().glowIntensity);

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    // Timing
    LARGE_INTEGER freq, lastTime, currentTime;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&lastTime);

    CoreEngine::MeshData3D sceneMesh;

    // Main 3D Render Loop
    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT) {
                done = true;
            }
        }
        if (done) break;

        // Skip rendering when window is minimized
        if (g_isMinimized) {
            Sleep(15);
            continue;
        }

        // Conflict-Free Window Resize Handling (executed between frames)
        if (g_resizePending) {
            int w = g_newWidth.load();
            int h = g_newHeight.load();
            if (renderer.Resize(w, h)) {
                terminal.OnResize(
                    w, h,
                    renderer.GetVisibleWidth(),
                    renderer.GetVisibleHeight()
                );
            }
            g_resizePending = false;
        }

        // Calculate delta time
        QueryPerformanceCounter(&currentTime);
        float dt = static_cast<float>(currentTime.QuadPart - lastTime.QuadPart) / freq.QuadPart;
        lastTime = currentTime;

        // Update 3D terminal state with word-wrapping
        terminal.Update(dt, fontCaster);

        // Build 3D extruded polygonal mesh with dynamic bounds and margins
        terminal.BuildSceneMesh(
            fontCaster,
            renderer.GetFps(),
            renderer.GetGpuName(),
            renderer.GetVramMB(),
            sceneMesh
        );

        // DirectX 12 Render Pass
        renderer.BeginFrame();
        renderer.RenderMesh(sceneMesh);
        renderer.EndFrame();
    }

    // Graceful Exit / Shutdown Procedures
    terminal.Shutdown();
    renderer.Shutdown();

    DestroyWindow(hWnd);
    UnregisterClassW(CLASS_NAME, hInstance);
    return 0;
}
