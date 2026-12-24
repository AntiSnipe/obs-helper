#include "antisnipe-helper.hpp"

#include "obs-output-controller.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <memory>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QFrame>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <QWizard>
#include <QWizardPage>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("antisnipe-obs-helper", "en-US")

namespace antisnipe {

namespace {

std::unique_ptr<ObsOutputController> outputController;
QWidget *helperDock = nullptr;
QLabel *statusLabel = nullptr;
QLabel *antisnipeStatusLabel = nullptr;
QLabel *trackHelpLabel = nullptr;
QComboBox *trackCombo = nullptr;
QCheckBox *autoStartCheck = nullptr;
QNetworkAccessManager *networkManager = nullptr;
QTimer *probeTimer = nullptr;
QWizard *setupWizard = nullptr;
QWizardPage *wizardTestPage = nullptr;
QLabel *wizardTestStatus = nullptr;
bool wizardComplete = false;
bool wizardTestPending = false;
bool wizardTestPassed = false;
bool testOutputStartedManually = false;
int wizardTestAttempt = 0;

constexpr const char *kConfigSection = "AntiSnipeHelper";
constexpr const char *kConfigAudioTrack = "AudioTrack";
constexpr const char *kConfigAutoStart = "AutoStartWithObs";
constexpr const char *kConfigWizardComplete = "WizardComplete";

config_t *profileConfig()
{
    return obs_frontend_get_profile_config();
}

void saveSettings(const HelperConfig &config, bool completeWizard)
{
    config_t *configFile = profileConfig();
    if (!configFile) {
        return;
    }

    const HelperConfig normalized = normalizeConfig(config);
    config_set_int(configFile, kConfigSection, kConfigAudioTrack, normalized.audioTrack);
    config_set_bool(configFile, kConfigSection, kConfigAutoStart, normalized.autoStartWithObs);
    config_set_bool(configFile, kConfigSection, kConfigWizardComplete, completeWizard);
    config_save_safe(configFile, "tmp", nullptr);
}

HelperConfig loadSettings()
{
    HelperConfig config{};
    config_t *configFile = profileConfig();
    if (!configFile) {
        return config;
    }

    config_set_default_int(configFile, kConfigSection, kConfigAudioTrack, kDefaultAudioTrack);
    config_set_default_bool(configFile, kConfigSection, kConfigAutoStart, true);
    config_set_default_bool(configFile, kConfigSection, kConfigWizardComplete, false);

    config.audioTrack = static_cast<int>(config_get_int(configFile, kConfigSection, kConfigAudioTrack));
    config.autoStartWithObs = config_get_bool(configFile, kConfigSection, kConfigAutoStart);
    wizardComplete = config_get_bool(configFile, kConfigSection, kConfigWizardComplete);
    return normalizeConfig(config);
}

QString trackName(int track)
{
    return QString("Track %1").arg(track);
}

const char *stateText(OutputState state)
{
    switch (state) {
    case OutputState::Starting:
        return "Starting VOD-safe output";
    case OutputState::Running:
        return "VOD-safe output running";
    case OutputState::Reconnecting:
        return "VOD-safe output reconnecting";
    case OutputState::Error:
        return "VOD-safe output failed. Check OBS logs.";
    case OutputState::Stopped:
    default:
        return "Waiting for OBS stream";
    }
}

QString stateStyle(OutputState state)
{
    switch (state) {
    case OutputState::Running:
        return "background:#16351f;color:#8be28b;border:1px solid #275b35;border-radius:4px;padding:7px 8px;font-weight:600;";
    case OutputState::Starting:
    case OutputState::Reconnecting:
        return "background:#342b14;color:#e8c766;border:1px solid #5d4c24;border-radius:4px;padding:7px 8px;font-weight:600;";
    case OutputState::Error:
        return "background:#3a1717;color:#ff9b9b;border:1px solid #6b2a2a;border-radius:4px;padding:7px 8px;font-weight:600;";
    case OutputState::Stopped:
    default:
        return "background:#20242b;color:#d2d7df;border:1px solid #343a44;border-radius:4px;padding:7px 8px;font-weight:600;";
    }
}

void refreshDockStatus()
{
    if (!statusLabel || !outputController) {
        return;
    }
    statusLabel->setText(stateText(outputController->state()));
    if (outputController->state() == OutputState::Error && !outputController->lastError().empty()) {
        statusLabel->setText(
            QString("VOD-safe output failed: %1")
                .arg(QString::fromStdString(outputController->lastError())));
    }
    statusLabel->setStyleSheet(stateStyle(outputController->state()));

    if (trackHelpLabel) {
        const HelperConfig config = outputController->config();
        trackHelpLabel->setText(QString("Put music off %1 in OBS Advanced Audio Properties. "
                                        "YouTube receives this clean mix through AntiSnipe.")
                                    .arg(trackName(config.audioTrack)));
    }
}

void updateWizardNavigation()
{
    if (!setupWizard || !wizardTestPage) {
        return;
    }
    setupWizard->button(QWizard::NextButton)
        ->setEnabled(setupWizard->currentPage() != wizardTestPage || wizardTestPassed);
}

void finishWizardTest(bool passed, const QString &message)
{
    wizardTestPending = false;
    wizardTestPassed = passed;
    if (wizardTestStatus) {
        wizardTestStatus->setText(message);
    }
    updateWizardNavigation();

    if (passed && testOutputStartedManually && outputController) {
        outputController->stop();
        testOutputStartedManually = false;
    }
}

HelperConfig configFromDock()
{
    HelperConfig config{};
    if (trackCombo) {
        config.audioTrack = trackCombo->currentData().toInt();
    }
    if (autoStartCheck) {
        config.autoStartWithObs = autoStartCheck->isChecked();
    }
    return normalizeConfig(config);
}

void updateControllerFromDock(bool persist)
{
    if (!outputController) {
        return;
    }
    const HelperConfig config = configFromDock();
    outputController->updateConfig(config);
    if (persist) {
        saveSettings(config, wizardComplete);
    }
    refreshDockStatus();
}

void setAntiSnipeDetected(bool detected)
{
    if (!antisnipeStatusLabel) {
        return;
    }

    if (detected) {
        antisnipeStatusLabel->setText("AntiSnipe detected");
        antisnipeStatusLabel->setStyleSheet(
            "background:#16351f;color:#8be28b;border:1px solid #275b35;border-radius:4px;padding:7px 8px;font-weight:600;");
    } else {
        antisnipeStatusLabel->setText("Waiting for AntiSnipe");
        antisnipeStatusLabel->setStyleSheet(
            "background:#342b14;color:#e8c766;border:1px solid #5d4c24;border-radius:4px;padding:7px 8px;font-weight:600;");
    }
}

void probeAntiSnipe()
{
    if (!networkManager) {
        return;
    }

    QNetworkRequest request{QUrl(kServerInfoUrl)};
    request.setTransferTimeout(1500);
    QNetworkReply *reply = networkManager->get(request);
    QObject *context = helperDock ? static_cast<QObject *>(helperDock) : static_cast<QObject *>(QApplication::instance());
    QObject::connect(reply, &QNetworkReply::finished, context, [reply]() {
        const int statusCode =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = reply->error() == QNetworkReply::NoError &&
                        statusCode >= 200 && statusCode < 300;
        bool vodSafeActive = false;
        if (ok) {
            const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
            if (document.isObject()) {
                vodSafeActive = document.object().value("vodSafeActive").toBool(false);
            }
        }
        setAntiSnipeDetected(ok);
        if (wizardTestPending) {
            if (vodSafeActive && outputController &&
                outputController->state() == OutputState::Running) {
                finishWizardTest(
                    true,
                    "Test passed. AntiSnipe received the VOD-safe stream and the test output was stopped.");
            } else if (outputController && outputController->state() == OutputState::Error) {
                const QString error = QString::fromStdString(outputController->lastError());
                finishWizardTest(
                    false,
                    error.isEmpty()
                        ? "Test failed. AntiSnipe did not receive the VOD-safe stream."
                        : QString("Test failed: %1").arg(error));
            }
        }
        reply->deleteLater();
    });
}

void clearDockPointers()
{
    helperDock = nullptr;
    statusLabel = nullptr;
    antisnipeStatusLabel = nullptr;
    trackHelpLabel = nullptr;
    trackCombo = nullptr;
    autoStartCheck = nullptr;
    networkManager = nullptr;
    probeTimer = nullptr;
    wizardTestPage = nullptr;
    wizardTestStatus = nullptr;
}

void handleFrontendEvent(enum obs_frontend_event event, void *)
{
    if (!outputController) {
        return;
    }

    const HelperConfig config = outputController->config();
    switch (event) {
    case OBS_FRONTEND_EVENT_STREAMING_STARTED:
        if (config.autoStartWithObs) {
            outputController->start();
            refreshDockStatus();
        }
        break;
    case OBS_FRONTEND_EVENT_STREAMING_STOPPING:
    case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
        outputController->stop();
        refreshDockStatus();
        break;
    case OBS_FRONTEND_EVENT_EXIT:
        outputController->stop();
        refreshDockStatus();
        break;
    default:
        break;
    }
}

void openSetupGuide(void *)
{
    QDesktopServices::openUrl(QUrl(kSetupGuideUrl));
}

void showSetupWizard();

QLabel *bodyLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    return label;
}

QFrame *sectionCard(QWidget *parent)
{
    auto *card = new QFrame(parent);
    card->setObjectName("sectionCard");
    card->setFrameShape(QFrame::NoFrame);
    return card;
}

QLabel *sectionTitle(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName("sectionTitle");
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

QLabel *mutedLabel(const QString &text, QWidget *parent)
{
    auto *label = bodyLabel(text, parent);
    label->setObjectName("mutedLabel");
    return label;
}

void applySavedConfigToDock(const HelperConfig &config)
{
    if (trackCombo) {
        const int index = trackCombo->findData(config.audioTrack);
        if (index >= 0) {
            trackCombo->setCurrentIndex(index);
        }
    }
    if (autoStartCheck) {
        autoStartCheck->setChecked(config.autoStartWithObs);
    }
}

QWidget *createHelperDock()
{
    auto *dock = new QWidget();
    dock->setObjectName("AntiSnipeHelperDock");
    dock->setStyleSheet(
        "#AntiSnipeHelperDock{background:#181818;color:#f0f0f0;}"
        "QLabel{color:#f0f0f0;background:transparent;}"
        "QLabel#mutedLabel{color:#c9c9c9;}"
        "QLabel#sectionTitle{color:#f5f5f5;font-weight:600;}"
        "QFrame#sectionCard{background:#1f1f1f;border:1px solid #333333;border-radius:4px;}"
        "QComboBox{background:#242424;color:#f0f0f0;border:1px solid #3f3f3f;border-radius:3px;padding:5px 7px;}"
        "QComboBox:hover{border-color:#555555;}"
        "QCheckBox{color:#e7e7e7;spacing:6px;}"
        "QPushButton{background:#1f4fa3;color:#ffffff;border:1px solid #2d61b8;border-radius:4px;padding:7px 9px;font-weight:600;}"
        "QPushButton:hover{background:#285db8;}"
        "QPushButton#secondaryButton{background:#242424;color:#eeeeee;border:1px solid #3f3f3f;}"
        "QPushButton#secondaryButton:hover{background:#303030;border-color:#525252;}");

    auto *layout = new QVBoxLayout(dock);
    layout->setContentsMargins(10, 9, 10, 10);
    layout->setSpacing(9);

    auto *title = new QLabel("AntiSnipe OBS Helper", dock);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 2);
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    layout->addWidget(mutedLabel(
        "Keeps YouTube on a clean VOD-safe audio mix while your main OBS stream still goes through AntiSnipe.",
        dock));

    auto *statusRow = new QVBoxLayout();
    statusRow->setSpacing(6);
    statusLabel = new QLabel("Waiting for OBS stream", dock);
    antisnipeStatusLabel = new QLabel("Waiting for AntiSnipe", dock);
    statusRow->addWidget(antisnipeStatusLabel);
    statusRow->addWidget(statusLabel);
    layout->addLayout(statusRow);
    setAntiSnipeDetected(false);
    refreshDockStatus();

    auto *setupCard = sectionCard(dock);
    auto *setupLayout = new QVBoxLayout(setupCard);
    setupLayout->setContentsMargins(10, 10, 10, 10);
    setupLayout->setSpacing(6);
    setupLayout->addWidget(sectionTitle("Simple setup", setupCard));
    setupLayout->addWidget(mutedLabel("1. Start AntiSnipe.", setupCard));
    setupLayout->addWidget(mutedLabel("2. In OBS, keep music unchecked on the selected track.", setupCard));
    setupLayout->addWidget(mutedLabel("3. Click Start Test before going live.", setupCard));
    trackHelpLabel = mutedLabel("", setupCard);
    setupLayout->addWidget(trackHelpLabel);
    layout->addWidget(setupCard);

    auto *settingsCard = sectionCard(dock);
    auto *settingsLayout = new QVBoxLayout(settingsCard);
    settingsLayout->setContentsMargins(10, 10, 10, 10);
    settingsLayout->setSpacing(7);
    settingsLayout->addWidget(sectionTitle("VOD-safe mix", settingsCard));
    auto *trackRow = new QHBoxLayout();
    trackRow->addWidget(new QLabel("Clean audio track", settingsCard));
    trackCombo = new QComboBox(dock);
    for (int track = 1; track <= 6; ++track) {
        trackCombo->addItem(trackName(track), track);
    }
    trackRow->addWidget(trackCombo, 1);
    settingsLayout->addLayout(trackRow);

    autoStartCheck = new QCheckBox("Start with OBS streaming", dock);
    autoStartCheck->setChecked(true);
    settingsLayout->addWidget(autoStartCheck);
    layout->addWidget(settingsCard);

    if (outputController) {
        applySavedConfigToDock(outputController->config());
    }

    auto *buttonGrid = new QGridLayout();
    buttonGrid->setSpacing(7);
    auto *startButton = new QPushButton("Start Test", dock);
    auto *stopButton = new QPushButton("Stop", dock);
    auto *wizardButton = new QPushButton("Setup Wizard", dock);
    auto *guideButton = new QPushButton("Guide", dock);
    stopButton->setObjectName("secondaryButton");
    guideButton->setObjectName("secondaryButton");
    buttonGrid->addWidget(startButton, 0, 0);
    buttonGrid->addWidget(stopButton, 0, 1);
    buttonGrid->addWidget(wizardButton, 1, 0);
    buttonGrid->addWidget(guideButton, 1, 1);
    layout->addLayout(buttonGrid);

    QObject::connect(trackCombo, &QComboBox::currentTextChanged, dock, [](const QString &) {
        updateControllerFromDock(true);
    });
    QObject::connect(autoStartCheck, &QCheckBox::toggled, dock, [](bool) {
        updateControllerFromDock(true);
    });
    QObject::connect(startButton, &QPushButton::clicked, dock, []() {
        if (outputController) {
            updateControllerFromDock(true);
            outputController->start();
            refreshDockStatus();
        }
    });
    QObject::connect(stopButton, &QPushButton::clicked, dock, []() {
        if (outputController) {
            outputController->stop();
            refreshDockStatus();
        }
    });
    QObject::connect(guideButton, &QPushButton::clicked, dock, []() {
        openSetupGuide(nullptr);
    });
    QObject::connect(wizardButton, &QPushButton::clicked, dock, []() {
        showSetupWizard();
    });

    layout->addStretch(1);
    refreshDockStatus();
    return dock;
}

QWizardPage *wizardPage(const QString &titleText, const QString &body, QWizard *wizard)
{
    auto *page = new QWizardPage(wizard);
    page->setTitle(titleText);
    auto *layout = new QVBoxLayout(page);
    layout->addWidget(bodyLabel(body, page));
    layout->addStretch(1);
    return page;
}

void showSetupWizard()
{
    if (setupWizard) {
        setupWizard->raise();
        setupWizard->activateWindow();
        return;
    }

    QWidget *parent = helperDock ? helperDock : QApplication::activeWindow();
    setupWizard = new QWizard(parent);
    setupWizard->setWindowTitle("AntiSnipe Helper Setup");
    setupWizard->setWizardStyle(QWizard::ModernStyle);
    setupWizard->setOption(QWizard::NoBackButtonOnStartPage);
    setupWizard->setButtonText(QWizard::FinishButton, "Save and Finish");
    wizardTestPending = false;
    wizardTestPassed = false;
    testOutputStartedManually = false;

    setupWizard->addPage(wizardPage(
        "Start AntiSnipe first",
        "Open the AntiSnipe desktop app and keep it running. The helper will show AntiSnipe detected when it can reach the local app.",
        setupWizard));

    auto *trackPage = new QWizardPage(setupWizard);
    trackPage->setTitle("Pick the clean YouTube track");
    auto *trackLayout = new QVBoxLayout(trackPage);
    trackLayout->addWidget(bodyLabel(
        "Choose the OBS audio track that does not include music. Most people should use Track 2.",
        trackPage));
    auto *wizardTrackCombo = new QComboBox(trackPage);
    for (int track = 1; track <= 6; ++track) {
        wizardTrackCombo->addItem(trackName(track), track);
    }
    if (outputController) {
        const int index = wizardTrackCombo->findData(outputController->config().audioTrack);
        if (index >= 0) {
            wizardTrackCombo->setCurrentIndex(index);
        }
    }
    trackLayout->addWidget(wizardTrackCombo);
    trackLayout->addWidget(bodyLabel(
        "In OBS Advanced Audio Properties, uncheck music on this track. Leave voice and game audio checked.",
        trackPage));
    trackLayout->addStretch(1);
    setupWizard->addPage(trackPage);

    auto *testPage = new QWizardPage(setupWizard);
    wizardTestPage = testPage;
    testPage->setTitle("Run a quick test");
    auto *testLayout = new QVBoxLayout(testPage);
    auto *testStatus = bodyLabel("Click Start Test, then confirm AntiSnipe receives the VOD-safe stream.", testPage);
    wizardTestStatus = testStatus;
    testLayout->addWidget(testStatus);
    auto *testButton = new QPushButton("Start Test", testPage);
    testLayout->addWidget(testButton);
    testLayout->addWidget(bodyLabel(
        "If this fails, check that the AntiSnipe app is open and OBS has an active scene with video.",
        testPage));
    testLayout->addStretch(1);
    setupWizard->addPage(testPage);

    setupWizard->addPage(wizardPage(
        "You are ready",
        "AntiSnipe Helper will start automatically when OBS streaming starts. You can rerun this wizard from the dock anytime.",
        setupWizard));

    QObject::connect(wizardTrackCombo, &QComboBox::currentTextChanged, setupWizard, [wizardTrackCombo](const QString &) {
        if (!trackCombo || !outputController) {
            return;
        }
        const int index = trackCombo->findData(wizardTrackCombo->currentData().toInt());
        if (index >= 0) {
            trackCombo->setCurrentIndex(index);
            updateControllerFromDock(true);
            wizardTestPassed = false;
            if (wizardTestStatus) {
                wizardTestStatus->setText("Audio track changed. Run Start Test again before continuing.");
            }
            updateWizardNavigation();
        }
    });

    QObject::connect(testButton, &QPushButton::clicked, setupWizard, [testStatus]() {
        if (!outputController) {
            return;
        }
        updateControllerFromDock(true);
        wizardTestPending = true;
        wizardTestPassed = false;
        testOutputStartedManually = !obs_frontend_streaming_active();
        const int attempt = ++wizardTestAttempt;
        testStatus->setText("Connecting to AntiSnipe and verifying the VOD-safe stream...");
        updateWizardNavigation();
        const bool started = outputController->start();
        refreshDockStatus();
        if (!started) {
            finishWizardTest(
                false,
                outputController->lastError().empty()
                    ? "Test could not start. Make sure AntiSnipe is open."
                    : QString("Test could not start: %1")
                          .arg(QString::fromStdString(outputController->lastError())));
            return;
        }

        probeAntiSnipe();
        QTimer::singleShot(750, setupWizard, []() { probeAntiSnipe(); });
        QTimer::singleShot(2000, setupWizard, []() { probeAntiSnipe(); });
        QTimer::singleShot(10000, setupWizard, [attempt]() {
            if (wizardTestPending && wizardTestAttempt == attempt) {
                finishWizardTest(
                    false,
                    "Test timed out. Confirm AntiSnipe is open, then try again.");
                if (testOutputStartedManually && outputController) {
                    outputController->stop();
                    testOutputStartedManually = false;
                }
            }
        });
    });

    QObject::connect(setupWizard, &QWizard::currentIdChanged, setupWizard, [](int) {
        updateWizardNavigation();
    });

    QObject::connect(setupWizard, &QWizard::finished, helperDock ? helperDock : setupWizard, [](int result) {
        if (result == QDialog::Accepted) {
            wizardComplete = true;
            saveSettings(configFromDock(), wizardComplete);
        }
        setupWizard->deleteLater();
        setupWizard = nullptr;
        wizardTestPage = nullptr;
        wizardTestStatus = nullptr;
        wizardTestPending = false;
        testOutputStartedManually = false;
    });
    QObject::connect(setupWizard, &QObject::destroyed, QApplication::instance(), []() {
        setupWizard = nullptr;
        wizardTestPage = nullptr;
        wizardTestStatus = nullptr;
        wizardTestPending = false;
        testOutputStartedManually = false;
    });

    setupWizard->show();
    updateWizardNavigation();
}

} // namespace

HelperConfig normalizeConfig(HelperConfig config)
{
    if (config.audioTrack < 1 || config.audioTrack > 6) {
        config.audioTrack = kDefaultAudioTrack;
    }
    if (config.audioBitrateKbps <= 0) {
        config.audioBitrateKbps = kDefaultAudioBitrateKbps;
    }
    return config;
}

} // namespace antisnipe

bool obs_module_load(void)
{
    blog(LOG_INFO, "[AntiSnipe Helper] loaded");
    const antisnipe::HelperConfig savedConfig = antisnipe::loadSettings();
    antisnipe::outputController =
        std::make_unique<antisnipe::ObsOutputController>(savedConfig);
    antisnipe::outputController->setStateChangedCallback([]() {
        QMetaObject::invokeMethod(
            QApplication::instance(),
            []() {
                antisnipe::refreshDockStatus();
                if (!antisnipe::wizardTestPending || !antisnipe::outputController) {
                    return;
                }
                if (antisnipe::outputController->state() == antisnipe::OutputState::Error) {
                    const QString error =
                        QString::fromStdString(antisnipe::outputController->lastError());
                    antisnipe::finishWizardTest(
                        false,
                        error.isEmpty()
                            ? "Test failed. The VOD-safe output stopped."
                            : QString("Test failed: %1").arg(error));
                } else if (antisnipe::outputController->state() == antisnipe::OutputState::Running) {
                    antisnipe::probeAntiSnipe();
                }
            },
            Qt::QueuedConnection);
    });
    obs_frontend_add_event_callback(antisnipe::handleFrontendEvent, nullptr);
    obs_frontend_add_tools_menu_item("AntiSnipe Helper Setup Guide", antisnipe::openSetupGuide, nullptr);
    antisnipe::helperDock = antisnipe::createHelperDock();
    obs_frontend_add_dock_by_id("antisnipe-helper", "AntiSnipe Helper", antisnipe::helperDock);
    QObject::connect(antisnipe::helperDock, &QObject::destroyed, antisnipe::helperDock, []() {
        antisnipe::clearDockPointers();
    });
    antisnipe::networkManager = new QNetworkAccessManager(antisnipe::helperDock);
    antisnipe::probeTimer = new QTimer(antisnipe::helperDock);
    QObject::connect(antisnipe::probeTimer, &QTimer::timeout, antisnipe::helperDock, []() {
        antisnipe::probeAntiSnipe();
    });
    antisnipe::probeTimer->start(3000);
    antisnipe::probeAntiSnipe();
    if (!antisnipe::wizardComplete) {
        QTimer::singleShot(500, antisnipe::helperDock, []() {
            antisnipe::showSetupWizard();
        });
    }
    return true;
}

void obs_module_unload(void)
{
    obs_frontend_remove_event_callback(antisnipe::handleFrontendEvent, nullptr);
    if (antisnipe::outputController) {
        antisnipe::outputController->setStateChangedCallback({});
    }
    if (antisnipe::setupWizard) {
        antisnipe::setupWizard->close();
        antisnipe::setupWizard->deleteLater();
        antisnipe::setupWizard = nullptr;
    }
    antisnipe::clearDockPointers();
    antisnipe::outputController.reset();
    blog(LOG_INFO, "[AntiSnipe Helper] unloaded");
}

const char *obs_module_description(void)
{
    return "Publishes a local VOD-safe output for AntiSnipe.";
}
