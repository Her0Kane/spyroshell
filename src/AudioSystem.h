#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>

namespace CoreEngine {

struct AudioConfig {
    bool        enabled           = true;
    std::string keypressSfxPath   = "assets/sfx/keypress.wav";
    std::string commandSfxPath    = "assets/sfx/command.wav";
    bool        idleAnimEnabled   = true;
    float       animSpeed         = 1.0f;
    float       glowIntensity     = 1.0f;
};

class AudioSystem {
public:
    AudioSystem();
    ~AudioSystem();

    // Initialize audio system and load config.ini (generates default WAVs if missing)
    bool Initialize(const std::string& configFilePath = "config.ini");

    // Load or reload settings from INI file
    bool LoadConfig(const std::string& configFilePath);

    // Playback methods
    void PlayKeypress();
    void PlayCommand();

    // Accessors
    const AudioConfig& GetConfig() const { return m_config; }
    void SetAudioEnabled(bool enabled) { m_config.enabled = enabled; }
    bool IsAudioEnabled() const { return m_config.enabled; }

private:
    AudioConfig m_config;
    std::string m_configPath;

    // Helper to generate default synthetic sci-fi retro WAV files if none exist
    void EnsureDefaultAudioFiles();
    bool GenerateWaveFile(const std::string& path, int soundType);
};

} // namespace CoreEngine
