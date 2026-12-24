#pragma once

#include <cstdint>

namespace antisnipe {

constexpr const char *kPluginName = "AntiSnipe OBS Helper";
constexpr const char *kSetupGuideUrl = "https://github.com/AntiSnipe/obs-helper#setup";
constexpr const char *kServerInfoUrl = "http://127.0.0.1:3737/server-info";
constexpr const char *kVodSafeUrl = "rtmp://127.0.0.1:1936/vodsafe";
constexpr const char *kVodSafeKey = "vodsafe";
constexpr int kDefaultAudioTrack = 2;
constexpr int kDefaultAudioBitrateKbps = 128;

struct HelperConfig {
    int audioTrack = kDefaultAudioTrack;
    int audioBitrateKbps = kDefaultAudioBitrateKbps;
    bool autoStartWithObs = true;
};

HelperConfig normalizeConfig(HelperConfig config);

} // namespace antisnipe
