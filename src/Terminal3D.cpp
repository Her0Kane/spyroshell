#include "Terminal3D.h"
#include <algorithm>
#include <sstream>

namespace CoreEngine {

Terminal3D::Terminal3D()
    : m_visibleWidth(29.2f)
    , m_visibleHeight(21.9f)
    , m_pixelWidth(800)
    , m_pixelHeight(600)
    , m_scrollOffset(0)
    , m_autoScroll(true)
    , m_historyPos(-1)
    , m_cursorBlinkTimer(0.0f)
    , m_cursorVisible(true)
    , m_hChildProcess(NULL)
    , m_hChildThread(NULL)
    , m_hStdInWrite(NULL)
    , m_hStdOutRead(NULL)
    , m_hStdErrRead(NULL)
    , m_dwProcessId(0)
    , m_bRunning(false)
    , m_totalTime(0.0f)
{
}

Terminal3D::~Terminal3D() {
    Shutdown();
}

bool Terminal3D::Initialize(float visibleWidth, float visibleHeight) {
    m_visibleWidth  = visibleWidth;
    m_visibleHeight = visibleHeight;
    m_bRunning      = true;

    // Load audio & visual configuration from config.ini
    m_audio.Initialize("config.ini");

    // Welcome Banner in 3D
    AddLine("==========================================================================", DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f));
    AddLine("  CORE_ENGINE 3D [DIRECTX 12 MESH-CASTING SYSTEM]", DirectX::XMFLOAT4(0.0f, 1.0f, 0.6f, 1.0f));
    AddLine("  True 3D Extruded Polygonal Font Geometry with Dynamic Layout & Buffer", DirectX::XMFLOAT4(0.8f, 0.8f, 0.8f, 1.0f));
    AddLine("==========================================================================", DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f));
    AddLine(" * Subsystem: Interactive PowerShell terminal linked via asynchronous pipes.", DirectX::XMFLOAT4(0.7f, 0.9f, 0.7f, 1.0f));
    AddLine(" * Dynamic Window Resize: Frustum-adapted character placement with zero overflow.", DirectX::XMFLOAT4(0.0f, 0.85f, 1.0f, 1.0f));
    AddLine(" * Type any PowerShell command below (e.g. Get-Process, ls, $PSVersionTable)", DirectX::XMFLOAT4(0.9f, 0.9f, 0.9f, 1.0f));
    AddLine(" * Built-in commands: 'dxinfo', 'status', 'help', 'cls'/'clear', 'exit'", DirectX::XMFLOAT4(1.0f, 0.85f, 0.25f, 1.0f));
    AddLine(" * Controls: RMB + Drag = Orbit Camera | Scroll Wheel = History Scroll", DirectX::XMFLOAT4(0.6f, 0.8f, 1.0f, 1.0f));
    AddLine("--------------------------------------------------------------------------\n", DirectX::XMFLOAT4(0.4f, 0.4f, 0.4f, 1.0f));

    return StartPowerShell();
}

void Terminal3D::Shutdown() {
    if (!m_bRunning && !m_hChildProcess) return;
    m_bRunning = false;

    // 1. Send exit command into PowerShell stdin
    if (m_hStdInWrite) {
        DWORD written = 0;
        WriteFile(m_hStdInWrite, "exit\r\n", 6, &written, NULL);
        FlushFileBuffers(m_hStdInWrite);
        CloseHandle(m_hStdInWrite);
        m_hStdInWrite = NULL;
    }

    // 2. Wait up to 350ms for graceful process exit
    if (m_hChildProcess) {
        DWORD waitRes = WaitForSingleObject(m_hChildProcess, 350);
        if (waitRes == WAIT_TIMEOUT) {
            TerminateProcess(m_hChildProcess, 0);
        }
        CloseHandle(m_hChildProcess);
        m_hChildProcess = NULL;
    }

    if (m_hChildThread) {
        CloseHandle(m_hChildThread);
        m_hChildThread = NULL;
    }

    // 3. Close pipe handles to unblock reader threads
    if (m_hStdOutRead) {
        CloseHandle(m_hStdOutRead);
        m_hStdOutRead = NULL;
    }
    if (m_hStdErrRead) {
        CloseHandle(m_hStdErrRead);
        m_hStdErrRead = NULL;
    }

    // 4. Safely join reader threads
    if (m_outReaderThread.joinable()) {
        m_outReaderThread.join();
    }
    if (m_errReaderThread.joinable()) {
        m_errReaderThread.join();
    }
}

void Terminal3D::OnResize(int pixelWidth, int pixelHeight, float visibleWidth, float visibleHeight) {
    m_pixelWidth    = pixelWidth;
    m_pixelHeight   = pixelHeight;
    m_visibleWidth  = visibleWidth;
    m_visibleHeight = visibleHeight;
}

void Terminal3D::Update(float deltaTime, const FontCaster3D& fontCaster) {
    m_totalTime += deltaTime;

    // Cursor blink
    m_cursorBlinkTimer += deltaTime;
    if (m_cursorBlinkTimer >= 0.5f) {
        m_cursorBlinkTimer = 0.0f;
        m_cursorVisible = !m_cursorVisible;
    }

    // Drain background queue
    std::vector<TerminalLine3D> incoming;
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        while (!m_incomingQueue.empty()) {
            incoming.push_back(m_incomingQueue.front());
            m_incomingQueue.pop();
        }
    }

    if (incoming.empty()) return;

    // Calculate usable width with margin buffers
    float marginX = std::max(1.2f, m_visibleWidth * 0.05f);
    float usableWidth = (m_visibleWidth - marginX * 2.0f);
    float fontScale = std::clamp(usableWidth / 80.0f, 0.22f, 0.42f);

    for (const auto& item : incoming) {
        // Automatically word-wrap every incoming line so it never overflows
        std::vector<std::string> wrapped = fontCaster.WrapText(item.text, usableWidth, fontScale);
        for (const auto& wLine : wrapped) {
            std::string clean = wLine;
            if (!clean.empty() && clean.back() == '\r') {
                clean.pop_back();
            }
            m_lines.push_back({ clean, item.color });
        }
        if (m_autoScroll) {
            m_scrollOffset = 0;
        }
    }
}

void Terminal3D::BuildSceneMesh(
    const FontCaster3D& fontCaster,
    float fps,
    const std::string& gpuName,
    UINT vramMB,
    MeshData3D& outMesh
) {
    outMesh.Clear();

    // Calculate dynamic layout bounds with margins (buffer)
    const float marginX = std::max(1.2f, m_visibleWidth * 0.05f);
    const float marginY = std::max(0.8f, m_visibleHeight * 0.05f);

    const float leftX   = -m_visibleWidth * 0.5f + marginX;
    const float rightX  =  m_visibleWidth * 0.5f - marginX;
    const float topY    =  m_visibleHeight * 0.5f - marginY;
    const float bottomY = -m_visibleHeight * 0.5f + marginY;
    const float usableWidth = rightX - leftX;

    // Dynamic Font Scaling adapted to viewport width
    const float fontScale   = std::clamp(usableWidth / 80.0f, 0.22f, 0.42f);
    const float lineHeight  = fontCaster.GetLineHeight(fontScale);
    const float charAdvance = fontCaster.GetCharAdvance(fontScale);

    // Idle animation settings from configuration
    const float animTime    = m_totalTime * m_audio.GetConfig().animSpeed;
    const bool  enableAnim  = m_audio.GetConfig().idleAnimEnabled;

    // 1. Top 3D Header
    std::string headerTitle = "[CORE_ENGINE 3D // DIRECTX 12]";
    fontCaster.CastString(headerTitle, leftX, topY, 0.0f, DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f), fontScale * 1.25f, outMesh, animTime, enableAnim);

    // Decorative 3D Top Header Bar
    FontCaster3D::CastBox(
        leftX, topY - lineHeight * 0.35f, -0.15f,
        rightX, topY - lineHeight * 0.25f, 0.15f,
        DirectX::XMFLOAT4(0.0f, 0.5f, 0.8f, 1.0f),
        outMesh
    );

    // 2. 3D Diagnostics Bar
    float diagY = topY - lineHeight * 1.15f;
    std::string diag = "GPU: " + gpuName + " (" + std::to_string(vramMB) + " MB) | FPS: " +
                       std::to_string(static_cast<int>(fps)) + " | PS PID: " + std::to_string(m_dwProcessId) +
                       " | 3D FONT: BUFFERED & BOUNDED";
    fontCaster.CastString(diag, leftX, diagY, 0.0f, DirectX::XMFLOAT4(0.6f, 0.85f, 1.0f, 1.0f), fontScale * 0.85f, outMesh, animTime, enableAnim);

    // Separator under diagnostics
    FontCaster3D::CastBox(
        leftX, diagY - lineHeight * 0.30f, -0.10f,
        rightX, diagY - lineHeight * 0.25f, 0.10f,
        DirectX::XMFLOAT4(0.15f, 0.25f, 0.35f, 1.0f),
        outMesh
    );

    // 3. 3D Terminal History Area (Dynamically Sized)
    const float logTopY = diagY - lineHeight * 1.1f;
    const float logBottomY = bottomY + lineHeight * 2.8f;
    const float logAreaHeight = logTopY - logBottomY;
    const int maxVisibleLines = std::max(4, static_cast<int>(logAreaHeight / lineHeight));

    int totalLines = static_cast<int>(m_lines.size());
    int endIdx = totalLines - m_scrollOffset;
    if (endIdx > totalLines) endIdx = totalLines;
    int startIdx = std::max(0, endIdx - maxVisibleLines);

    float currentY = logTopY;
    for (int i = startIdx; i < endIdx; ++i) {
        if (i >= 0 && i < totalLines) {
            const auto& lineItem = m_lines[i];
            if (!lineItem.text.empty()) {
                // Ensure text strictly fits within usableWidth
                std::string displayText = lineItem.text;
                if (fontCaster.MeasureWidth(displayText, fontScale) > usableWidth) {
                    while (!displayText.empty() && fontCaster.MeasureWidth(displayText + "...", fontScale) > usableWidth) {
                        displayText.pop_back();
                    }
                    displayText += "...";
                }
                fontCaster.CastString(displayText, leftX, currentY, 0.0f, lineItem.color, fontScale, outMesh, animTime, enableAnim);
            }
        }
        currentY -= lineHeight;
    }

    // 4. 3D Command Input Separator Bar
    const float inputSepY = bottomY + lineHeight * 2.2f;
    FontCaster3D::CastBox(
        leftX, inputSepY, -0.15f,
        rightX, inputSepY + 0.08f, 0.15f,
        DirectX::XMFLOAT4(0.0f, 0.7f, 0.9f, 1.0f),
        outMesh
    );

    // 5. 3D Command Input Prompt
    const float promptY = bottomY + lineHeight * 1.15f;
    std::string promptPrefix = "PS core_engine> ";
    fontCaster.CastString(promptPrefix, leftX, promptY, 0.0f, DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f), fontScale, outMesh, animTime, enableAnim);

    float prefixWidth = fontCaster.MeasureWidth(promptPrefix, fontScale);
    float inputStartX = leftX + prefixWidth;
    float maxInputWidth = (rightX - inputStartX) - (charAdvance * 1.5f);

    // Dynamic input text slice: if input exceeds width, scroll the view so cursor is always visible
    std::string visibleInput = m_currentInput;
    if (fontCaster.MeasureWidth(visibleInput, fontScale) > maxInputWidth) {
        size_t startChar = 0;
        while (startChar < visibleInput.length() && fontCaster.MeasureWidth(visibleInput.substr(startChar), fontScale) > maxInputWidth) {
            startChar++;
        }
        visibleInput = "..." + visibleInput.substr(startChar);
    }

    fontCaster.CastString(visibleInput, inputStartX, promptY, 0.0f, DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f), fontScale, outMesh, animTime, enableAnim);

    // 6. Blinking 3D Cursor Block
    if (m_cursorVisible) {
        float inputWidth = fontCaster.MeasureWidth(visibleInput, fontScale);
        float cursorX = inputStartX + inputWidth + 0.08f;
        float cursorW = charAdvance * 0.75f;
        float cursorH = fontScale * 1.4f;

        // Keep cursor strictly inside right margin
        if (cursorX + cursorW > rightX) {
            cursorX = rightX - cursorW;
        }

        // Float cursor matching input prompt wave phase
        float cursorBobY = 0.0f;
        float cursorDepthOsc = 0.0f;
        if (enableAnim) {
            float phase = (animTime * 2.8f) + (cursorX * 0.45f) + (promptY * 0.25f);
            cursorBobY = sinf(phase) * 0.065f * fontScale;
            cursorDepthOsc = cosf(phase * 0.85f) * 0.045f * fontScale;
        }

        FontCaster3D::CastBox(
            cursorX, promptY - 0.04f + cursorBobY, -0.20f + cursorDepthOsc,
            cursorX + cursorW, promptY + cursorH + cursorBobY, 0.20f + cursorDepthOsc,
            DirectX::XMFLOAT4(0.0f, 1.0f, 0.6f, 1.0f),
            outMesh
        );
    }

    // 7. Footer Hint
    std::string hint = "[RMB+Drag: Orbit 3D Camera | Wheel: Scroll | Up/Down: History | 'dxinfo' 'help' 'cls']";
    fontCaster.CastString(hint, leftX, bottomY, 0.0f, DirectX::XMFLOAT4(0.45f, 0.55f, 0.65f, 1.0f), fontScale * 0.75f, outMesh, animTime, enableAnim);
}

void Terminal3D::OnChar(wchar_t ch) {
    if (ch == 8) { // Backspace
        if (!m_currentInput.empty()) {
            m_currentInput.pop_back();
            m_audio.PlayKeypress();
        }
    }
    else if (ch >= 32 && ch <= 126) {
        m_currentInput.push_back(static_cast<char>(ch));
        m_audio.PlayKeypress();
    }
    m_cursorVisible = true;
    m_cursorBlinkTimer = 0.0f;
}

void Terminal3D::OnKeyDown(WPARAM wParam) {
    if (wParam == VK_RETURN) {
        m_audio.PlayCommand();
        std::string cmd = m_currentInput;

        size_t start = cmd.find_first_not_of(" \t\r\n");
        size_t end   = cmd.find_last_not_of(" \t\r\n");
        std::string trimmed = (start == std::string::npos) ? "" : cmd.substr(start, end - start + 1);

        m_currentInput.clear();
        m_historyPos = -1;

        if (!trimmed.empty()) {
            if (m_history.empty() || m_history.back() != trimmed) {
                m_history.push_back(trimmed);
            }
            AddLine("PS core_engine> " + trimmed, DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f));
            ExecuteCommand(trimmed);
        }
    }
    else if (wParam == VK_UP) {
        if (!m_history.empty()) {
            if (m_historyPos == -1) m_historyPos = static_cast<int>(m_history.size()) - 1;
            else if (m_historyPos > 0) m_historyPos--;
            m_currentInput = m_history[m_historyPos];
        }
    }
    else if (wParam == VK_DOWN) {
        if (m_historyPos != -1) {
            if (++m_historyPos >= static_cast<int>(m_history.size())) {
                m_historyPos = -1;
                m_currentInput.clear();
            } else {
                m_currentInput = m_history[m_historyPos];
            }
        }
    }
    else if (wParam == VK_PRIOR) { // Page Up
        m_scrollOffset = std::min<int>(static_cast<int>(m_lines.size()), m_scrollOffset + 5);
        m_autoScroll = false;
    }
    else if (wParam == VK_NEXT) { // Page Down
        m_scrollOffset = std::max<int>(0, m_scrollOffset - 5);
        if (m_scrollOffset == 0) m_autoScroll = true;
    }
    else if (wParam == VK_ESCAPE) {
        m_currentInput.clear();
    }
}

void Terminal3D::OnMouseWheel(short delta) {
    int lines = delta / 120 * 3;
    m_scrollOffset = std::clamp<int>(m_scrollOffset + lines, 0, static_cast<int>(m_lines.size()));
    m_autoScroll = (m_scrollOffset == 0);
}

void Terminal3D::AddLine(const std::string& text, const DirectX::XMFLOAT4& color) {
    std::lock_guard<std::mutex> lock(m_queueMutex);
    m_incomingQueue.push({ text, color });
}

void Terminal3D::ClearScreen() {
    m_lines.clear();
    m_scrollOffset = 0;
    m_autoScroll = true;
    AddLine("[core_engine: 3D terminal display cleared]\n", DirectX::XMFLOAT4(0.5f, 0.5f, 0.5f, 1.0f));
}

void Terminal3D::ExecuteCommand(const std::string& cmd) {
    if (cmd == "cls" || cmd == "clear") {
        ClearScreen();
    }
    else if (cmd == "dxinfo") {
        AddLine("\n=== DIRECTX 12 3D SUBSYSTEM INFO ===", DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f));
        AddLine("  API:              Direct3D 12 (Feature Level 11_0+)", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  Font Pipeline:    3D Extruded Mesh Casting (FontCaster3D)", DirectX::XMFLOAT4(0.0f, 1.0f, 0.6f, 1.0f));
        AddLine("  Layout Engine:    Dynamic Viewport Adaptation + Word-Wrap Buffer", DirectX::XMFLOAT4(0.0f, 0.85f, 1.0f, 1.0f));
        AddLine("  Shading:          Blinn-Phong Lighting + Specular + Self-Illumination", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  Depth Stencil:    D32_FLOAT Real-Time Z-Buffering", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  Swap Chain:       Triple-Buffering (FLIP_DISCARD)", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  Clear Color:      Pure Black RGBA(0, 0, 0, 1)", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("=====================================\n", DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f));
    }
    else if (cmd == "status") {
        MEMORYSTATUSEX memInfo;
        memInfo.dwLength = sizeof(MEMORYSTATUSEX);
        GlobalMemoryStatusEx(&memInfo);

        AddLine("\n=== CORE_ENGINE STATUS ===", DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f));
        AddLine("  Viewport Bounds:   " + std::to_string(m_pixelWidth) + "x" + std::to_string(m_pixelHeight) + " px", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  Visible 3D Plane:  " + std::to_string(m_visibleWidth).substr(0, 5) + " x " + std::to_string(m_visibleHeight).substr(0, 5) + " units", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  3D Font Glyphs:    95 Extruded Polygonal Meshes (ASCII 32..126)", DirectX::XMFLOAT4(0.0f, 1.0f, 0.6f, 1.0f));
        AddLine("  PowerShell PID:    " + std::to_string(m_dwProcessId), DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  System RAM Free:   " + std::to_string(memInfo.ullAvailPhys / (1024 * 1024)) + " MB / " + std::to_string(memInfo.ullTotalPhys / (1024 * 1024)) + " MB", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("==========================\n", DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f));
    }
    else if (cmd == "help") {
        AddLine("\n=== CORE_ENGINE 3D COMMANDS ===", DirectX::XMFLOAT4(0.0f, 0.9f, 1.0f, 1.0f));
        AddLine("  help          - Display this assistance list", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  dxinfo        - Display DirectX 12 hardware & 3D font pipeline info", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  status        - Show engine viewport, RAM, and process diagnostics", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  clear / cls   - Clear 3D terminal display lines", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("  exit / quit   - Trigger clean shutdown procedure", DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
        AddLine("Any other input is forwarded live to PowerShell!\n", DirectX::XMFLOAT4(0.7f, 0.9f, 0.7f, 1.0f));
    }
    else if (cmd == "exit" || cmd == "quit") {
        PostQuitMessage(0);
    }
    else {
        SendToPowerShell(cmd);
    }
}

// Background thread reader worker
static void ReaderWorker(HANDLE hPipe, Terminal3D* terminal, DirectX::XMFLOAT4 color) {
    char buffer[4096];
    DWORD bytesRead = 0;

    while (terminal->IsRunning() && ReadFile(hPipe, buffer, sizeof(buffer) - 1, &bytesRead, NULL)) {
        if (bytesRead > 0) {
            buffer[bytesRead] = '\0';
            terminal->AddLine(std::string(buffer, bytesRead), color);
        }
    }
}

bool Terminal3D::StartPowerShell() {
    SECURITY_ATTRIBUTES saAttr;
    saAttr.nLength = sizeof(SECURITY_ATTRIBUTES);
    saAttr.bInheritHandle = TRUE;
    saAttr.lpSecurityDescriptor = NULL;

    HANDLE hStdOutWrite = NULL;
    HANDLE hStdErrWrite = NULL;
    HANDLE hStdInRead   = NULL;

    if (!CreatePipe(&m_hStdOutRead, &hStdOutWrite, &saAttr, 0)) return false;
    SetHandleInformation(m_hStdOutRead, HANDLE_FLAG_INHERIT, 0);

    if (!CreatePipe(&m_hStdErrRead, &hStdErrWrite, &saAttr, 0)) return false;
    SetHandleInformation(m_hStdErrRead, HANDLE_FLAG_INHERIT, 0);

    if (!CreatePipe(&hStdInRead, &m_hStdInWrite, &saAttr, 0)) return false;
    SetHandleInformation(m_hStdInWrite, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.hStdError  = hStdErrWrite;
    si.hStdOutput = hStdOutWrite;
    si.hStdInput  = hStdInRead;
    si.dwFlags   |= STARTF_USESTDHANDLES;

    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    char cmdLine[] = "powershell.exe -NoLogo -NoExit -ExecutionPolicy Bypass -Command -";

    BOOL success = CreateProcessA(
        NULL,
        cmdLine,
        NULL,
        NULL,
        TRUE,
        CREATE_NO_WINDOW,
        NULL,
        NULL,
        &si,
        &pi
    );

    CloseHandle(hStdOutWrite);
    CloseHandle(hStdErrWrite);
    CloseHandle(hStdInRead);

    if (!success) {
        CloseHandle(m_hStdOutRead);
        CloseHandle(m_hStdErrRead);
        CloseHandle(m_hStdInWrite);
        return false;
    }

    m_hChildProcess = pi.hProcess;
    m_hChildThread  = pi.hThread;
    m_dwProcessId   = pi.dwProcessId;

    // Spawn async reader threads (stdout = emerald green, stderr = crimson red)
    m_outReaderThread = std::thread(ReaderWorker, m_hStdOutRead, this, DirectX::XMFLOAT4(0.0f, 1.0f, 0.55f, 1.0f));
    m_errReaderThread = std::thread(ReaderWorker, m_hStdErrRead, this, DirectX::XMFLOAT4(1.0f, 0.35f, 0.35f, 1.0f));

    return true;
}

void Terminal3D::StopPowerShell() {
    Shutdown();
}

void Terminal3D::SendToPowerShell(const std::string& cmd) {
    if (!m_hStdInWrite) {
        AddLine("[ERROR] PowerShell session is offline.\n", DirectX::XMFLOAT4(1.0f, 0.2f, 0.2f, 1.0f));
        return;
    }

    std::string fullCmd = cmd + "\r\n";
    DWORD written = 0;
    WriteFile(m_hStdInWrite, fullCmd.c_str(), static_cast<DWORD>(fullCmd.length()), &written, NULL);
    FlushFileBuffers(m_hStdInWrite);
}

std::string Terminal3D::StripAnsi(const std::string& input) {
    std::string output;
    output.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '\x1b' && i + 1 < input.size() && input[i + 1] == '[') {
            i += 2;
            while (i < input.size() && (isdigit(input[i]) || input[i] == ';' || input[i] == '?')) {
                i++;
            }
            continue;
        }
        output += input[i];
    }
    return output;
}

} // namespace CoreEngine
