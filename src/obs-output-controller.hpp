#pragma once

#include "antisnipe-helper.hpp"

#include <atomic>
#include <functional>
#include <mutex>
#include <string>

struct obs_encoder;
struct obs_output;
struct obs_service;
struct calldata;

namespace antisnipe {

enum class OutputState {
    Stopped,
    Starting,
    Running,
    Reconnecting,
    Error,
};

class ObsOutputController {
public:
    explicit ObsOutputController(HelperConfig config);
    ~ObsOutputController();

    ObsOutputController(const ObsOutputController &) = delete;
    ObsOutputController &operator=(const ObsOutputController &) = delete;

    bool start();
    void stop();
    void updateConfig(HelperConfig config);
    void setStateChangedCallback(std::function<void()> callback);

    OutputState state() const;
    HelperConfig config() const;
    std::string lastError() const;

private:
    static void onOutputStarted(void *data, calldata *params);
    static void onOutputStopped(void *data, calldata *params);
    static void onOutputReconnect(void *data, calldata *params);
    static void onOutputReconnectSuccess(void *data, calldata *params);

    bool ensureOutput();
    void connectOutputSignals();
    void disconnectOutputSignals();
    void releaseOutput();
    void setState(OutputState state, const char *error = nullptr);

    HelperConfig config_;
    std::atomic<OutputState> state_{OutputState::Stopped};
    mutable std::mutex callbackMutex_;
    std::function<void()> stateChangedCallback_;
    mutable std::mutex errorMutex_;
    std::string lastError_;
    obs_output *output_ = nullptr;
    obs_service *service_ = nullptr;
    obs_encoder *videoEncoder_ = nullptr;
    obs_encoder *audioEncoder_ = nullptr;
};

} // namespace antisnipe
