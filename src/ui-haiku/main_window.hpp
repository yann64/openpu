// SPDX-License-Identifier: MIT
#pragma once

#include "ui_queue.hpp"

#include "openpu/api_client.hpp"
#include "openpu/app_update.hpp"
#include "openpu/job.hpp"
#include "openpu/storage.hpp"
#include "openpu/usb.hpp"

#include <Messenger.h>
#include <Window.h>

#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

class BButton;
class BCardView;
class BCheckBox;
class BFilePanel;
class BListView;
class BMenuField;
class BPopUpMenu;
class BStatusBar;
class BStringView;
class BTextControl;
class BTextView;
class BView;

namespace openpu::haiku {

/// Messages shared with the preferences window.
enum : uint32 {
    kMsgChooseFolder = 'chfd', ///< main window: open the folder panel
    kMsgSetLanguage = 'slng',  ///< main window: "language" (string, empty = system)
    kMsgSetAutoCheck = 'sach', ///< main window: "value" (bool)
    kMsgFolderChanged = 'fdch',///< preferences window: "path" (string)
};

class MainWindow : public BWindow {
public:
    /// `language`: two-letter language of the interface (for the guide links).
    explicit MainWindow(std::string language);
    ~MainWindow() override;
    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    void MessageReceived(BMessage* message) override;
    bool QuitRequested() override;

private:
    enum Page : int32 { Vehicles, Add, Updates, Download, Usb, Write, Done };

    // pages
    BView* buildVehiclesPage();
    BView* buildAddPage();
    BView* buildUpdatesPage();
    BView* buildDownloadPage();
    BView* buildUsbPage();
    BView* buildWritePage();
    BView* buildDonePage();
    void show(Page page);

    // vehicles
    void refreshVehicles();
    std::optional<Vehicle> selectedVehicle() const;
    void onVehicleSelected();
    void onAddVehicle();
    void onRemoveVehicle();
    void onCheckUpdates();

    // updates / download
    void showUpdates(const AvailableUpdates& updates);
    void updateDownloadButton();
    void onChooseFolder();
    void onFolderChosen(BMessage* message);
    void onStartDownload();
    void startDownload(const DownloadPlan& plan);
    void onDownloadProgress(const JobProgress& p);
    void onDownloaded(const DownloadedFiles& files);

    // usb
    void enterUsbPage();
    void refreshDrives();
    void onDriveSelected();
    void onPrepareUsb();
    void startWrite(const UsbDrive& drive);
    void onWriteProgress(const UsbProgress& p);
    void onWritten();

    // helpers
    template <typename F>
    void runAsync(F&& work);
    void joinWorker();
    void showError(const std::string& title, const std::string& detail);
    void showAbout();
    void showPreferences();
    void openGuide();
    void checkAppUpdate(bool manual);
    void offerAppUpdate(const AppRelease& release);
    void saveVehicles();
    void saveSettings();
    void updateDownloadDirLabel();

    UiQueue ui_;
    std::string language_;
    std::unique_ptr<Transport> transport_;
    std::unique_ptr<ApiClient> api_;
    std::unique_ptr<UsbBackend> usb_;
    VehicleStore store_;
    Settings settings_;
    std::filesystem::path settingsFile_;
    std::thread worker_;
    std::thread updateThread_; // OpenPU new-version check, independent of the main flow
    bool updateCheckRunning_ = false;
    CancelToken cancel_;
    BMessenger preferences_;
    BFilePanel* folderPanel_ = nullptr;

    // flow state
    std::optional<Vehicle> current_;
    AvailableUpdates updates_;
    DownloadedFiles files_;
    std::vector<UsbDrive> drives_;
    std::int32_t selectedDrive_ = -1;
    std::uint64_t payload_ = 0;

    // widgets
    BCardView* cards_ = nullptr;

    BListView* vehicleList_ = nullptr;
    BTextView* vehiclesEmpty_ = nullptr;
    BButton *removeButton_ = nullptr, *checkButton_ = nullptr;

    BTextControl *vinEntry_ = nullptr, *nameEntry_ = nullptr;
    BStringView* addStatus_ = nullptr;
    BButton* addConfirm_ = nullptr;

    BStringView* updatesTitle_ = nullptr;
    BTextView* updatesStatus_ = nullptr;
    BCheckBox *firmwareCheck_ = nullptr, *mapCheck_ = nullptr;
    BStringView* downloadDirLabel_ = nullptr;
    BButton *downloadButton_ = nullptr, *guideButton_ = nullptr;

    BStringView* licenseLabel_ = nullptr;
    BStatusBar *firmwareBar_ = nullptr, *mapBar_ = nullptr;
    BStringView* etaLabel_ = nullptr;
    BButton* cancelDownload_ = nullptr;

    BTextView* usbInfo_ = nullptr;
    BPopUpMenu* driveMenu_ = nullptr;
    BMenuField* driveField_ = nullptr;
    BStringView* usbStatus_ = nullptr;
    BButton* prepareButton_ = nullptr;

    BStatusBar* writeBar_ = nullptr;
    BStringView* writeDetail_ = nullptr;
    BButton* cancelWrite_ = nullptr;

    BButton* doneButton_ = nullptr;
};

} // namespace openpu::haiku
