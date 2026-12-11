# 🧊 core_engine — DirectX 12 3D Font, Dynamic Placement & Shutdown Procedures

A high-performance C++ engine application rendering true **DirectX 12 3D extruded polygonal characters** with a pitch-black background, 800x600 initial viewport resolution, dynamic viewport frustum adaptation with margins/buffers, conflict-free window resizing, and graceful shutdown procedures.

---

## 💎 Dynamic 3D Font & Layout System

### 1. Zero-Overflow Margin Buffering
- Previous text rendering suffered from fixed coordinate offsets that caused characters to cast too far to the right and overflow the window.
- The new **Dynamic Frustum Layout Engine** calculates the exact visible 3D world rectangle at the text plane ($Z = 0$):
  $$\text{VisibleHeight} = 2 \times D \times \tan\left(\frac{\text{FOV}}{2}\right)$$
  $$\text{VisibleWidth} = \text{VisibleHeight} \times \left(\frac{\text{WindowWidth}}{\text{WindowHeight}}\right)$$
- Margin Buffers (padding) are applied to both sides:
  $$\text{LeftX} = -\frac{\text{VisibleWidth}}{2} + \text{MarginX}$$
  $$\text{RightX} = \frac{\text{VisibleWidth}}{2} - \text{MarginX}$$
  $$\text{UsableWidth} = \text{RightX} - \text{LeftX}$$

### 2. Automatic Word & Line Wrapping
- Every incoming line from `powershell.exe` (including long process tables, directory trees, and paths) is automatically parsed and wrapped by `FontCaster3D::WrapText()` to fit strictly within `UsableWidth`.
- If an unbroken token/word is wider than the viewport, it is automatically chunked across lines.
- **Characters never clip or overflow past the right viewport margin!**

### 3. Conflict-Free Window Resizing (DirectX 12)
- Resizing a window in Direct3D 12 while command lists or render targets are in flight causes device removal or deadlock conflicts.
- **Conflict Prevention Architecture:**
  - `WM_SIZE` records atomic flags (`g_resizePending = true`, `g_newWidth`, `g_newHeight`) without interrupting active frame recording.
  - The render loop handles the resize **between frames** when the command list is closed:
    1. Flushes all GPU work with a strictly monotonic fence (`WaitForGpu()`).
    2. Releases backbuffer RTV references and depth-stencil texture resources.
    3. Calls `IDXGISwapChain::ResizeBuffers` with preserved swapchain flags.
    4. Recreates Render Target Views and Depth-Stencil View (`DXGI_FORMAT_D32_FLOAT`).
    5. Updates camera aspect ratio and notifies `Terminal3D::OnResize()`.
    6. Terminal dynamically recalculates font scale, margins, and reflows lines to the new window size in real-time.

---

## 🛑 Exit & Graceful Shutdown Procedures

A comprehensive multi-phase shutdown pipeline ensures zero memory leaks, no dangling pipes, and no orphaned background processes:

```
[ User Exit Trigger ] (typing 'exit'/'quit', clicking [X], Alt+F4, or WM_CLOSE)
         │
         ▼
[ 1. Terminal3D::Shutdown ]
  ├─ Send "exit\r\n" to PowerShell stdin
  ├─ Flush buffers & close stdin handle (signals EOF to child)
  ├─ Wait up to 350ms for graceful process exit
  ├─ TerminateProcess() fallback if child is non-responsive
  ├─ Close pipe handles (m_hStdOutRead, m_hStdErrRead) to unblock threads
  └─ Join reader threads (m_outReaderThread, m_errReaderThread)
         │
         ▼
[ 2. Renderer3D::Shutdown ]
  ├─ WaitForGpu() ensures GPU completes all in-flight rendering
  ├─ Unmap & release Constant Buffer
  ├─ Release Dynamic Vertex & Index Buffers
  ├─ Release Root Signature & Pipeline State Object (PSO)
  ├─ Release Depth-Stencil Texture & DSV Descriptor Heap
  ├─ Release Backbuffer RTVs & RTV Descriptor Heap
  ├─ Release Command Allocators, Command List, and Command Queue
  ├─ Release Fence & close Fence Event Handle
  ├─ Release SwapChain & D3D12 Device
         │
         ▼
[ 3. Win32 Clean Exit ]
  ├─ DestroyWindow(hWnd)
  ├─ UnregisterClassW(...)
  └─ PostQuitMessage(0) -> Exit Code 0
```

---

## 🕹️ Controls & Navigation

| Control | Action |
| :--- | :--- |
| **Keyboard Typing** | Types commands as 3D extruded polygonal characters |
| **Enter** | Executes command in background PowerShell session |
| **Up / Down Arrows** | Navigates through previous command history |
| **Window Resize (Drag)** | Dynamically scales and reflows the 3D terminal with zero conflicts |
| **Right Mouse Button + Drag** | **Orbits 3D Camera** around the terminal world to inspect character thickness and bevels |
| **Middle Mouse Button / Ctrl+R** | Resets camera to default perspective |
| **Mouse Scroll Wheel / PgUp / PgDn** | Scrolls through 3D terminal output history |

---

## 🚀 How to Run & Build

### Run Executable:
```powershell
f:\playground\core_engine\core_engine.exe
```

### 1-Click Rebuild (`build.bat`):
```powershell
cd f:\playground\core_engine
.\build.bat
```

---

## ✨ 3D Font Idle Animations & Dynamic Colored Glow

### 1. Per-Character 3D Idle Animations
Each character in the 3D terminal features an independent continuous idle animation:
- **Spatial Phase Offset:** Each glyph calculates its animation phase based on both horizontal and vertical coordinate placement:
  $$\text{Phase} = (\text{Time} \times 2.8) + (X \times 0.45) + (Y \times 0.25)$$
- **Traveling Wave Vertical Bob:** Characters gently bob up and down ($\Delta Y = \sin(\text{Phase}) \times 0.065 \times \text{Scale}$), creating an organic floating wave across the lines of text.
- **Depth Oscillation (Breathing):** Characters smoothly oscillate along the $Z$ depth axis ($\Delta Z = \cos(\text{Phase} \times 0.85) \times 0.045 \times \text{Scale}$), imparting holographic physical depth.
- The 3D cursor block also evaluates the prompt line's wave phase, tracking the exact bob of the input text.

### 2. Character-Color Rim & Aura Glow (DirectX 12 Shader)
- Each 3D character illuminates with a **faint neon rim and aura glow matching its exact text color** (Cyan prompt, Emerald output, Crimson errors, Gold diagnostic metrics).
- **Fresnel Rim Optics:** Implemented in the Direct3D 12 HLSL Pixel Shader:
  $$\text{Rim} = (1.0 - \text{saturate}(N \cdot V))^{2.5} \times 0.70$$
  $$\text{Pulse} = 0.88 + 0.12 \times \sin(\text{Time} \times 2.8 + X \times 0.45)$$
  $$\text{Glow} = \text{Color}_{\text{RGB}} \times (0.28 + \text{Rim}) \times \text{Pulse} \times \text{GlowIntensity}$$
- Produces vibrant, luminous extruded character bevels on pure black background without blurring or multi-pass overhead.

---

## 🎛️ Configuration File (`config.ini`)

The engine reads `config.ini` at startup to customize SFX sound files, idle animations, and glow intensity:

```ini
; ==============================================================================
;   core_engine Configuration File
;   Configures Audio (SFX) and Visuals (Idle Animations & Glow)
; ==============================================================================

[Audio]
; Master toggle for all sound effects (true / false)
Enabled=true

; WAV audio file path for keyboard keystrokes
KeypressSFX=assets/sfx/keypress.wav

; WAV audio file path for command execution (Enter key)
CommandSFX=assets/sfx/command.wav

[Visuals]
; Enable dynamic per-character 3D idle floating and breathing animations (true / false)
IdleAnimation=true

; Speed multiplier for character idle wave animation (1.0 = standard)
AnimationSpeed=1.0

; Faint holographic edge/rim glow intensity matching character color (0.0 = off, 1.0 = default, 2.0 = bright)
GlowIntensity=1.0
```

### 🔊 Procedural Audio & Non-Blocking Playback
- **Zero Asset Hassle:** If SFX `.wav` files are missing on first run, `AudioSystem` procedurally synthesizes 44.1 kHz 16-bit mono PCM `.wav` files:
  - `assets/sfx/keypress.wav`: Tactile mechanical keyboard click (~32ms snap decay with transient pitch drop).
  - `assets/sfx/command.wav`: Futuristic dual-harmonic confirmation chime (880 Hz $\to$ 1318.5 Hz).
- **Zero Latency:** Uses Win32 Multimedia API (`PlaySoundA`) with asynchronous flag `SND_ASYNC | SND_FILENAME | SND_NODEFAULT` so typing remains instantaneous at 60+ FPS.

---

## 📂 Source Code Files

- [**`src/Font3D.h`**](file:///f:/playground/core_engine/src/Font3D.h) & [**`src/Font3D.cpp`**](file:///f:/playground/core_engine/src/Font3D.cpp) — 3D Font mesh definitions, `FontCaster3D`, dynamic word-wrapping, and per-glyph traveling wave idle bob & breathing.
- [**`src/Renderer3D.h`**](file:///f:/playground/core_engine/src/Renderer3D.h) & [**`src/Renderer3D.cpp`**](file:///f:/playground/core_engine/src/Renderer3D.cpp) — DirectX 12 3D Pipeline, HLSL Fresnel rim glow shader, conflict-free `Resize()`, and monotonic fence synchronization.
- [**`src/Terminal3D.h`**](file:///f:/playground/core_engine/src/Terminal3D.h) & [**`src/Terminal3D.cpp`**](file:///f:/playground/core_engine/src/Terminal3D.cpp) — Dynamic 3D layout, word-wrapping, input audio triggers, and multi-phase `Shutdown()`.
- [**`src/AudioSystem.h`**](file:///f:/playground/core_engine/src/AudioSystem.h) & [**`src/AudioSystem.cpp`**](file:///f:/playground/core_engine/src/AudioSystem.cpp) — `config.ini` parser, procedural WAV synthesis, and asynchronous sound playback.
- [**`src/main.cpp`**](file:///f:/playground/core_engine/src/main.cpp) — Win32 entry point, between-frame deferred resize handling, audio/visual config wiring, and graceful shutdown.
- [**`config.ini`**](file:///f:/playground/core_engine/config.ini) — INI configuration sourcing keystroke and command SFX WAV paths and visual settings.
#   s p y r o s h e l l  
 