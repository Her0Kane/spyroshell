#include "AudioSystem.h"
#include <mmsystem.h>
#include <fstream>
#include <cmath>
#include <vector>
#include <algorithm>
#include <direct.h> // _mkdir

#pragma comment(lib, "winmm.lib")

namespace CoreEngine {

#pragma pack(push, 1)
struct WavHeader {
    char     riff[4] = { 'R', 'I', 'F', 'F' };
    uint32_t fileSize = 0;
    char     wave[4] = { 'W', 'A', 'V', 'E' };
    char     fmt[4]  = { 'f', 'm', 't', ' ' };
    uint32_t fmtSize = 16;
    uint16_t audioFormat = 1; // PCM
    uint16_t numChannels = 1; // Mono
    uint32_t sampleRate = 44100;
    uint32_t byteRate = 44100 * 2;
    uint16_t blockAlign = 2;
    uint16_t bitsPerSample = 16;
    char     data[4] = { 'd', 'a', 't', 'a' };
    uint32_t dataSize = 0;
};
#pragma pack(pop)

AudioSystem::AudioSystem() = default;

AudioSystem::~AudioSystem() = default;

bool AudioSystem::Initialize(const std::string& configFilePath) {
    m_configPath = configFilePath;
    LoadConfig(m_configPath);
    EnsureDefaultAudioFiles();
    return true;
}

bool AudioSystem::LoadConfig(const std::string& configFilePath) {
    m_configPath = configFilePath;

    // If config file doesn't exist, generate default config.ini with documentation comments
    std::ifstream testFile(m_configPath);
    if (!testFile.is_open()) {
        std::ofstream out(m_configPath);
        if (out.is_open()) {
            out << "; ==============================================================\n"
                << ";   CORE_ENGINE CONFIGURATION FILE\n"
                << "; ==============================================================\n\n"
                << "[Audio]\n"
                << "; Master audio switch: true / false\n"
                << "Enabled=true\n\n"
                << "; Path to WAV sound effect triggered on terminal keystroke\n"
                << "KeypressSFX=assets/sfx/keypress.wav\n\n"
                << "; Path to WAV sound effect triggered on command execution (Enter)\n"
                << "CommandSFX=assets/sfx/command.wav\n\n"
                << "[Visuals]\n"
                << "; Enable 3D character idle floating wave animation: true / false\n"
                << "IdleAnimation=true\n\n"
                << "; Idle animation speed multiplier\n"
                << "AnimationSpeed=1.0\n\n"
                << "; Character neon edge glow intensity (0.0 = off, 1.0 = standard, 2.0 = vibrant)\n"
                << "GlowIntensity=1.0\n";
            out.close();
        }
    } else {
        testFile.close();
    }

    char buffer[MAX_PATH];

    // Read [Audio] Enabled
    GetPrivateProfileStringA("Audio", "Enabled", "true", buffer, sizeof(buffer), m_configPath.c_str());
    std::string enabledStr = buffer;
    m_config.enabled = (enabledStr == "true" || enabledStr == "1" || enabledStr == "yes");

    // Read [Audio] KeypressSFX
    GetPrivateProfileStringA("Audio", "KeypressSFX", "assets/sfx/keypress.wav", buffer, sizeof(buffer), m_configPath.c_str());
    m_config.keypressSfxPath = buffer;

    // Read [Audio] CommandSFX
    GetPrivateProfileStringA("Audio", "CommandSFX", "assets/sfx/command.wav", buffer, sizeof(buffer), m_configPath.c_str());
    m_config.commandSfxPath = buffer;

    // Read [Visuals] IdleAnimation
    GetPrivateProfileStringA("Visuals", "IdleAnimation", "true", buffer, sizeof(buffer), m_configPath.c_str());
    std::string animStr = buffer;
    m_config.idleAnimEnabled = (animStr == "true" || animStr == "1" || animStr == "yes");

    // Read [Visuals] AnimationSpeed
    GetPrivateProfileStringA("Visuals", "AnimationSpeed", "1.0", buffer, sizeof(buffer), m_configPath.c_str());
    m_config.animSpeed = static_cast<float>(atof(buffer));
    if (m_config.animSpeed <= 0.0f) m_config.animSpeed = 1.0f;

    // Read [Visuals] GlowIntensity
    GetPrivateProfileStringA("Visuals", "GlowIntensity", "1.0", buffer, sizeof(buffer), m_configPath.c_str());
    m_config.glowIntensity = static_cast<float>(atof(buffer));
    if (m_config.glowIntensity < 0.0f) m_config.glowIntensity = 0.0f;

    return true;
}

void AudioSystem::PlayKeypress() {
    if (!m_config.enabled) return;
    PlaySoundA(m_config.keypressSfxPath.c_str(), NULL, SND_ASYNC | SND_FILENAME | SND_NODEFAULT);
}

void AudioSystem::PlayCommand() {
    if (!m_config.enabled) return;
    PlaySoundA(m_config.commandSfxPath.c_str(), NULL, SND_ASYNC | SND_FILENAME | SND_NODEFAULT);
}

void AudioSystem::EnsureDefaultAudioFiles() {
    _mkdir("assets");
    _mkdir("assets/sfx");

    // Check if keypress SFX exists
    std::ifstream kf(m_config.keypressSfxPath);
    if (!kf.is_open()) {
        GenerateWaveFile(m_config.keypressSfxPath, 0); // 0 = Keypress click
    } else {
        kf.close();
    }

    // Check if command SFX exists
    std::ifstream cf(m_config.commandSfxPath);
    if (!cf.is_open()) {
        GenerateWaveFile(m_config.commandSfxPath, 1); // 1 = Command confirmation chime
    } else {
        cf.close();
    }
}

bool AudioSystem::GenerateWaveFile(const std::string& path, int soundType) {
    const uint32_t sampleRate = 44100;
    std::vector<int16_t> samples;

    const double PI = 3.14159265358979323846;

    if (soundType == 0) {
        // Crisp tactile mechanical key click (~32ms)
        const float duration = 0.032f;
        const size_t numSamples = static_cast<size_t>(sampleRate * duration);
        samples.resize(numSamples);

        for (size_t i = 0; i < numSamples; ++i) {
            float t = static_cast<float>(i) / sampleRate;
            float env = expf(-t * 110.0f); // Fast exponential snap decay
            float freq = 1800.0f - (t * 22000.0f); // Descending pitch transient
            if (freq < 400.0f) freq = 400.0f;

            float wave = sinf(static_cast<float>(2.0 * PI * freq * t));
            // Add subtle noise click
            float noise = (static_cast<float>(rand() % 1000) / 500.0f - 1.0f) * 0.25f;

            float val = (wave + noise) * env * 22000.0f;
            samples[i] = static_cast<int16_t>(std::clamp(val, -32760.0f, 32760.0f));
        }
    } else {
        // Futuristic two-tone confirmation chime (~140ms)
        const float duration = 0.14f;
        const size_t numSamples = static_cast<size_t>(sampleRate * duration);
        samples.resize(numSamples);

        for (size_t i = 0; i < numSamples; ++i) {
            float t = static_cast<float>(i) / sampleRate;
            float env = expf(-t * 22.0f); // Smooth exponential ring-down

            // First 50ms = 880 Hz (A5), remainder = 1318 Hz (E6)
            float freq = (t < 0.045f) ? 880.0f : 1318.5f;
            float wave1 = sinf(static_cast<float>(2.0 * PI * freq * t));
            float wave2 = sinf(static_cast<float>(2.0 * PI * (freq * 2.0f) * t)) * 0.25f; // Harmonic

            float val = (wave1 + wave2) * env * 25000.0f;
            samples[i] = static_cast<int16_t>(std::clamp(val, -32760.0f, 32760.0f));
        }
    }

    WavHeader header;
    header.sampleRate = sampleRate;
    header.byteRate = sampleRate * 2;
    header.dataSize = static_cast<uint32_t>(samples.size() * sizeof(int16_t));
    header.fileSize = 36 + header.dataSize;

    std::ofstream file(path, std::ios::binary);
    if (!file.is_open()) return false;

    file.write(reinterpret_cast<const char*>(&header), sizeof(header));
    file.write(reinterpret_cast<const char*>(samples.data()), header.dataSize);
    file.close();
    return true;
}

} // namespace CoreEngine
