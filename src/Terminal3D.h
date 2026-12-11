#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <string>
#include <vector>
#include <queue>
#include <mutex>
#include <thread>
#include <atomic>
#include <DirectXMath.h>
#include "Font3D.h"
#include "AudioSystem.h"

namespace CoreEngine {

struct TerminalLine3D {
    std::string         text;
    DirectX::XMFLOAT4   color;
};

class Terminal3D {
public:
    Terminal3D();
    ~Terminal3D();

    bool Initialize(float visibleWidth = 29.2f, float visibleHeight = 21.9f);
    void Shutdown();

    AudioSystem& GetAudio() { return m_audio; }
    const AudioSystem& GetAudio() const { return m_audio; }


    // Dynamic viewport & resize handler
    void OnResize(int pixelWidth, int pixelHeight, float visibleWidth, float visibleHeight);

    // Update terminal state (drains incoming PowerShell pipes, updates cursor blink)
    void Update(float deltaTime, const FontCaster3D& fontCaster);

    // Build the complete 3D scene mesh with dynamic boundaries, margins, and word wrapping
    void BuildSceneMesh(
        const FontCaster3D& fontCaster,
        float fps,
        const std::string& gpuName,
        UINT vramMB,
        MeshData3D& outMesh
    );

    // Keyboard & input events
    void OnChar(wchar_t ch);
    void OnKeyDown(WPARAM wParam);
    void OnMouseWheel(short delta);

    // Add line to terminal
    void AddLine(const std::string& text, const DirectX::XMFLOAT4& color);
    void ClearScreen();

    bool IsRunning() const { return m_bRunning; }

private:
    // Dynamic Layout Dimensions & Buffers
    float                       m_visibleWidth;
    float                       m_visibleHeight;
    int                         m_pixelWidth;
    int                         m_pixelHeight;

    // Terminal Log Lines (Wrapped)
    std::vector<TerminalLine3D> m_lines;
    int                         m_scrollOffset;
    bool                        m_autoScroll;

    // Command Input
    std::string                 m_currentInput;
    std::vector<std::string>    m_history;
    int                         m_historyPos;
    float                       m_cursorBlinkTimer;
    bool                        m_cursorVisible;

    // Subprocess (PowerShell) Handles
    HANDLE                      m_hChildProcess;
    HANDLE                      m_hChildThread;
    HANDLE                      m_hStdInWrite;
    HANDLE                      m_hStdOutRead;
    HANDLE                      m_hStdErrRead;
    DWORD                       m_dwProcessId;

    std::atomic<bool>           m_bRunning;
    std::thread                 m_outReaderThread;
    std::thread                 m_errReaderThread;

    std::mutex                  m_queueMutex;
    std::queue<TerminalLine3D>  m_incomingQueue;

    bool StartPowerShell();
    void StopPowerShell();
    void SendToPowerShell(const std::string& cmd);
    void ExecuteCommand(const std::string& cmd);

    static std::string StripAnsi(const std::string& input);
    // Audio & Visual Animation State
    AudioSystem                 m_audio;
    float                       m_totalTime;
};

} // namespace CoreEngine
