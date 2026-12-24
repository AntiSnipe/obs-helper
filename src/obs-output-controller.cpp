#include "obs-output-controller.hpp"

#include <obs.h>
#include <obs-module.h>
#include <obs-frontend-api.h>

namespace antisnipe {

namespace {

obs_encoder_t *createFallbackVideoEncoder()
{
    video_t *video = obs_get_video();
    if (!video) {
        blog(LOG_WARNING, "[AntiSnipe Helper] OBS video subsystem is not ready");
        return nullptr;
    }

    obs_data_t *settings = obs_data_create();
    obs_data_set_int(settings, "bitrate", 2500);
    obs_data_set_string(settings, "rate_control", "CBR");
    obs_data_set_string(settings, "preset", "veryfast");
    obs_data_set_string(settings, "profile", "main");

    obs_encoder_t *encoder = obs_video_encoder_create(
        "obs_x264",
        "AntiSnipe VOD-safe video",
        settings,
        nullptr);
    obs_data_release(settings);

    if (encoder) {
        obs_encoder_set_video(encoder, video);
    }
    return encoder;
}

} // namespace

ObsOutputController::ObsOutputController(HelperConfig config)
    : config_(normalizeConfig(config))
{
}

ObsOutputController::~ObsOutputController()
{
    stop();
    releaseOutput();
}

bool ObsOutputController::start()
{
    const OutputState currentState = state();
    if (currentState == OutputState::Running ||
        currentState == OutputState::Starting ||
        currentState == OutputState::Reconnecting) {
        return true;
    }

    if (!ensureOutput()) {
        setState(OutputState::Error, "Could not create the OBS helper output.");
        return false;
    }

    setState(OutputState::Starting);
    blog(LOG_INFO,
         "[AntiSnipe Helper] VOD-safe output start requested: %s/%s track=%d bitrate=%d",
         kVodSafeUrl,
         kVodSafeKey,
         config_.audioTrack,
         config_.audioBitrateKbps);

    if (!obs_output_start(output_)) {
        const char *error = obs_output_get_last_error(output_);
        blog(LOG_WARNING,
             "[AntiSnipe Helper] failed to start VOD-safe output: %s",
             error && *error ? error : "unknown error");
        setState(OutputState::Error, error && *error ? error : "OBS rejected the output start request.");
        releaseOutput();
        return false;
    }

    // OBS emits the output's "start" signal only after the RTMP connection
    // actually succeeds. Keep showing Starting until that signal arrives.
    return true;
}

void ObsOutputController::stop()
{
    if (state() == OutputState::Stopped) {
        return;
    }

    blog(LOG_INFO, "[AntiSnipe Helper] VOD-safe output stop requested");
    if (output_ && obs_output_active(output_)) {
        obs_output_stop(output_);
    }
    setState(OutputState::Stopped);
    releaseOutput();
}

void ObsOutputController::updateConfig(HelperConfig config)
{
    const HelperConfig normalized = normalizeConfig(config);
    const bool encoderSettingsChanged =
        normalized.audioTrack != config_.audioTrack ||
        normalized.audioBitrateKbps != config_.audioBitrateKbps;
    const bool wasActive =
        state() == OutputState::Starting ||
        state() == OutputState::Running ||
        state() == OutputState::Reconnecting;

    config_ = normalized;
    if (wasActive && encoderSettingsChanged) {
        blog(LOG_INFO,
             "[AntiSnipe Helper] audio settings changed while active; restarting output");
        stop();
        start();
    } else if (state() == OutputState::Stopped || state() == OutputState::Error) {
        releaseOutput();
    }
}

void ObsOutputController::setStateChangedCallback(std::function<void()> callback)
{
    std::lock_guard<std::mutex> lock(callbackMutex_);
    stateChangedCallback_ = std::move(callback);
}

OutputState ObsOutputController::state() const
{
    return state_.load();
}

HelperConfig ObsOutputController::config() const
{
    return config_;
}

std::string ObsOutputController::lastError() const
{
    std::lock_guard<std::mutex> lock(errorMutex_);
    return lastError_;
}

void ObsOutputController::onOutputStarted(void *data, calldata *)
{
    auto *controller = static_cast<ObsOutputController *>(data);
    controller->setState(OutputState::Running);
}

void ObsOutputController::onOutputStopped(void *data, calldata *params)
{
    auto *controller = static_cast<ObsOutputController *>(data);
    const int code = static_cast<int>(calldata_int(params, "code"));
    const char *lastError = calldata_string(params, "last_error");
    if (code == OBS_OUTPUT_SUCCESS) {
        controller->setState(OutputState::Stopped);
    } else {
        controller->setState(
            OutputState::Error,
            lastError && *lastError ? lastError : "The VOD-safe output disconnected.");
    }
}

void ObsOutputController::onOutputReconnect(void *data, calldata *)
{
    auto *controller = static_cast<ObsOutputController *>(data);
    controller->setState(OutputState::Reconnecting);
}

void ObsOutputController::onOutputReconnectSuccess(void *data, calldata *)
{
    auto *controller = static_cast<ObsOutputController *>(data);
    controller->setState(OutputState::Running);
}

void ObsOutputController::setState(OutputState state, const char *error)
{
    state_.store(state);
    {
        std::lock_guard<std::mutex> lock(errorMutex_);
        if (error && *error) {
            lastError_ = error;
        } else if (state != OutputState::Error) {
            lastError_.clear();
        }
    }

    std::function<void()> callback;
    {
        std::lock_guard<std::mutex> lock(callbackMutex_);
        callback = stateChangedCallback_;
    }
    if (callback) {
        callback();
    }
}

bool ObsOutputController::ensureOutput()
{
    if (output_) {
        return true;
    }

    obs_data_t *serviceSettings = obs_data_create();
    obs_data_set_string(serviceSettings, "service", "Custom");
    obs_data_set_string(serviceSettings, "server", kVodSafeUrl);
    obs_data_set_string(serviceSettings, "key", kVodSafeKey);

    service_ = obs_service_create(
        "rtmp_common",
        "AntiSnipe VOD-safe service",
        serviceSettings,
        nullptr);
    obs_data_release(serviceSettings);

    if (!service_) {
        blog(LOG_WARNING, "[AntiSnipe Helper] failed to create RTMP service");
        releaseOutput();
        return false;
    }

    obs_data_t *outputSettings = obs_data_create();
    output_ = obs_output_create(
        "rtmp_output",
        "AntiSnipe VOD-safe output",
        outputSettings,
        nullptr);
    obs_data_release(outputSettings);

    if (!output_) {
        blog(LOG_WARNING, "[AntiSnipe Helper] failed to create RTMP output");
        releaseOutput();
        return false;
    }

    connectOutputSignals();
    obs_output_set_service(output_, service_);

    obs_output_t *streamingOutput = obs_frontend_get_streaming_output();
    if (streamingOutput) {
        obs_encoder_t *streamingVideo = obs_output_get_video_encoder(streamingOutput);
        if (streamingVideo) {
            videoEncoder_ = obs_encoder_get_ref(streamingVideo);
        }
        obs_output_release(streamingOutput);
    }

    if (!videoEncoder_) {
        blog(LOG_INFO, "[AntiSnipe Helper] OBS streaming encoder unavailable; using x264 fallback");
        videoEncoder_ = createFallbackVideoEncoder();
    }

    if (!videoEncoder_) {
        blog(LOG_WARNING, "[AntiSnipe Helper] failed to create fallback video encoder");
        releaseOutput();
        return false;
    }

    obs_data_t *audioSettings = obs_data_create();
    obs_data_set_int(audioSettings, "bitrate", config_.audioBitrateKbps);
    const size_t mixerIndex = static_cast<size_t>(config_.audioTrack - 1);
    audioEncoder_ = obs_audio_encoder_create(
        "ffmpeg_aac",
        "AntiSnipe VOD-safe audio",
        audioSettings,
        mixerIndex,
        nullptr);
    obs_data_release(audioSettings);

    if (!audioEncoder_) {
        blog(LOG_WARNING, "[AntiSnipe Helper] failed to create AAC audio encoder");
        releaseOutput();
        return false;
    }

    audio_t *audio = obs_get_audio();
    if (!audio) {
        blog(LOG_WARNING, "[AntiSnipe Helper] OBS audio subsystem is not ready");
        releaseOutput();
        return false;
    }

    obs_encoder_set_audio(audioEncoder_, audio);
    obs_output_set_video_encoder(output_, videoEncoder_);
    obs_output_set_audio_encoder(output_, audioEncoder_, 0);
    return true;
}

void ObsOutputController::connectOutputSignals()
{
    if (!output_) {
        return;
    }
    signal_handler_t *signals = obs_output_get_signal_handler(output_);
    signal_handler_connect(signals, "start", onOutputStarted, this);
    signal_handler_connect(signals, "stop", onOutputStopped, this);
    signal_handler_connect(signals, "reconnect", onOutputReconnect, this);
    signal_handler_connect(signals, "reconnect_success", onOutputReconnectSuccess, this);
}

void ObsOutputController::disconnectOutputSignals()
{
    if (!output_) {
        return;
    }
    signal_handler_t *signals = obs_output_get_signal_handler(output_);
    signal_handler_disconnect(signals, "start", onOutputStarted, this);
    signal_handler_disconnect(signals, "stop", onOutputStopped, this);
    signal_handler_disconnect(signals, "reconnect", onOutputReconnect, this);
    signal_handler_disconnect(signals, "reconnect_success", onOutputReconnectSuccess, this);
}

void ObsOutputController::releaseOutput()
{
    if (output_) {
        disconnectOutputSignals();
        obs_output_release(output_);
        output_ = nullptr;
    }
    if (service_) {
        obs_service_release(service_);
        service_ = nullptr;
    }
    if (videoEncoder_) {
        obs_encoder_release(videoEncoder_);
        videoEncoder_ = nullptr;
    }
    if (audioEncoder_) {
        obs_encoder_release(audioEncoder_);
        audioEncoder_ = nullptr;
    }
}

} // namespace antisnipe
