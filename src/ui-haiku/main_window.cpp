// SPDX-License-Identifier: MIT
#include "main_window.hpp"

#include "openpu/archive.hpp"
#include "openpu/format.hpp"
#include "openpu/version.hpp"
#include "openpu/vin.hpp"

#include <Alert.h>
#include <Application.h>
#include <Button.h>
#include <CardLayout.h>
#include <CardView.h>
#include <CheckBox.h>
#include <ControlLook.h>
#include <Entry.h>
#include <FilePanel.h>
#include <LayoutBuilder.h>
#include <ListView.h>
#include <Menu.h>
#include <MenuBar.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <ScrollView.h>
#include <SeparatorView.h>
#include <StatusBar.h>
#include <StringView.h>
#include <TextControl.h>
#include <TextView.h>
#include <Url.h>
#include <private/interface/AboutWindow.h>

#include "i18n.hpp" // after the BeAPI headers: defines _()

#include <algorithm>
#include <system_error>
#include <utility>

namespace openpu::haiku {

namespace fs = std::filesystem;

namespace {

constexpr const char* kSignature = "application/x-vnd.openpu-OpenPU";

enum : uint32 {
    kMsgAddVehicle = 'addv',
    kMsgRemoveVehicle = 'remv',
    kMsgCheckUpdates = 'chku',
    kMsgVehicleSelected = 'vsel',
    kMsgBack = 'back',
    kMsgAddConfirm = 'addc',
    kMsgVinChanged = 'vinc',
    kMsgVinEntered = 'vine',
    kMsgUpdateToggled = 'uptg',
    kMsgDownload = 'dnld',
    kMsgGuide = 'guid',
    kMsgStop = 'stop',
    kMsgDriveSelected = 'drvs',
    kMsgRefreshDrives = 'drvr',
    kMsgPrepare = 'prep',
    kMsgFinish = 'fini',
    kMsgFolderChosen = 'fdok',
    kMsgAbout = 'abou',
    kMsgPreferences = 'pref',
    kMsgCheckAppUpdate = 'chka',
    kMsgActivate = 'actv', ///< preferences window: bring it to the front
};

// --- small widget helpers ------------------------------------------------------------------------

BStringView* heading(const std::string& text)
{
    auto* view = new BStringView(nullptr, text.c_str());
    BFont font(be_bold_font);
    font.SetSize(font.Size() * 1.4F);
    view->SetFont(&font);
    view->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    return view;
}

/// Read-only, word-wrapped text with the panel background (BStringView does not wrap).
/// Never taller than its text, so that the glue of the page takes the spare space.
class ProseView : public BTextView {
public:
    ProseView() : BTextView(static_cast<const char*>(nullptr)) {}

    void GetHeightForWidth(float width, float* min, float* max, float* preferred) override
    {
        float minHeight = 0;
        float preferredHeight = 0;
        BTextView::GetHeightForWidth(width, &minHeight, nullptr, &preferredHeight);
        const float height = std::max(minHeight, preferredHeight);
        if (min != nullptr)
            *min = height;
        if (max != nullptr)
            *max = height;
        if (preferred != nullptr)
            *preferred = height;
    }
};

BTextView* prose(const std::string& text = {})
{
    auto* view = new ProseView();
    view->MakeEditable(false);
    view->MakeSelectable(false);
    view->SetWordWrap(true);
    view->SetStylable(false);
    view->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    view->SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
    const rgb_color textColor = ui_color(B_PANEL_TEXT_COLOR);
    view->SetFontAndColor(be_plain_font, B_FONT_ALL, &textColor);
    view->SetText(text.c_str());
    view->SetExplicitMinSize(BSize(360, B_SIZE_UNSET));
    return view;
}

void setText(BTextView* view, const std::string& text)
{
    view->SetText(text.c_str());
    view->InvalidateLayout();
}

void setVisible(BView* view, bool visible)
{
    if (view->IsHidden(view) == !visible)
        return;
    if (visible)
        view->Show();
    else
        view->Hide();
}

BStringView* label(const std::string& text = {})
{
    auto* view = new BStringView(nullptr, text.c_str());
    view->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    return view;
}

BButton* button(const std::string& text, uint32 what)
{
    return new BButton(nullptr, text.c_str(), new BMessage(what));
}

/// Text with a bold first paragraph (the title), as in the Haiku alerts of the system applications.
BAlert* makeAlert(const std::string& title, const std::string& detail, const char* b0, const char* b1 = nullptr,
                  alert_type type = B_INFO_ALERT)
{
    const std::string text = detail.empty() ? title : title + "\n\n" + detail;
    auto* alert = new BAlert("OpenPU", text.c_str(), b0, b1, nullptr, B_WIDTH_AS_USUAL, B_EVEN_SPACING, type);
    BTextView* view = alert->TextView();
    view->SetStylable(true);
    view->SetFontAndColor(0, static_cast<int32>(title.size()), be_bold_font);
    alert->SetShortcut(0, B_ESCAPE);
    return alert;
}

/// Synchronous question: 0 for the first (cancel) button, 1 for the second one.
int32 ask(const std::string& title, const std::string& detail, const char* cancel, const char* ok,
          bool destructive = false)
{
    BAlert* alert = makeAlert(title, detail, cancel, ok, destructive ? B_WARNING_ALERT : B_INFO_ALERT);
    if (destructive)
        alert->SetDefaultButton(alert->ButtonAt(0)); // Enter must not erase anything
    return alert->Go();
}

void openUrl(const std::string& url)
{
    if (!url.empty())
        (void)BUrl(url.c_str(), false).OpenWithPreferredApplication(false);
}

std::string headUnitText(const Vehicle& v)
{
    switch (v.type) {
    case HeadUnitType::Nac: return "NAC";
    case HeadUnitType::Rcc: return "RCC";
    case HeadUnitType::Aio: return "AIO";
    case HeadUnitType::CronyNav: return _("Crony (navigation)");
    case HeadUnitType::CronyNonav: return _("Crony (no navigation)");
    case HeadUnitType::Unknown: break;
    }
    return _("unknown head unit");
}

std::string updateText(const UpdateInfo& u)
{
    return compose(_("version %1, %2"), {u.version, formatSize(u.size)});
}

std::string apiErrorText(const ApiError& e)
{
    switch (e.kind()) {
    case ApiError::Kind::Network: return _("The update server cannot be reached. Check your Internet connection.");
    case ApiError::Kind::Server:
    case ApiError::Kind::BadResponse: return _("The update server returned an error. Try again later.");
    case ApiError::Kind::InvalidVin: return _("This VIN is not valid.");
    }
    return e.what();
}

bool hasPendingFiles(const Vehicle& v)
{
    return !v.pendingFirmware.empty() || !v.pendingMap.empty();
}

float percent(std::uint64_t done, std::uint64_t total)
{
    return total > 0 ? static_cast<float>(static_cast<double>(done) * 100.0 / static_cast<double>(total)) : 0.0F;
}

// --- vehicle list item ---------------------------------------------------------------------------

class VehicleItem : public BListItem {
public:
    VehicleItem(std::string title, std::string detail) : title_(std::move(title)), detail_(std::move(detail)) {}

    void DrawItem(BView* owner, BRect frame, bool /*complete*/) override
    {
        const rgb_color background =
            ui_color(IsSelected() ? B_LIST_SELECTED_BACKGROUND_COLOR : B_LIST_BACKGROUND_COLOR);
        const rgb_color text = ui_color(IsSelected() ? B_LIST_SELECTED_ITEM_TEXT_COLOR : B_LIST_ITEM_TEXT_COLOR);
        owner->SetLowColor(background);
        owner->FillRect(frame, B_SOLID_LOW);

        const float padding = be_control_look->DefaultLabelSpacing();
        font_height bold{};
        be_bold_font->GetHeight(&bold);
        font_height plain{};
        be_plain_font->GetHeight(&plain);

        owner->SetDrawingMode(B_OP_OVER);
        owner->SetHighColor(text);
        owner->SetFont(be_bold_font);
        float y = frame.top + padding + bold.ascent;
        owner->DrawString(title_.c_str(), BPoint(frame.left + padding, y));
        owner->SetFont(be_plain_font);
        owner->SetHighColor(blend_color(text, background, 160)); // dimmed second line
        y += bold.descent + bold.leading + plain.ascent + 2;
        owner->DrawString(detail_.c_str(), BPoint(frame.left + padding, y));
        owner->SetDrawingMode(B_OP_COPY);
    }

    void Update(BView* owner, const BFont* font) override
    {
        BListItem::Update(owner, font);
        font_height bold{};
        be_bold_font->GetHeight(&bold);
        font_height plain{};
        be_plain_font->GetHeight(&plain);
        const float padding = be_control_look->DefaultLabelSpacing();
        SetHeight(bold.ascent + bold.descent + bold.leading + plain.ascent + plain.descent + 2 + 2 * padding);
    }

private:
    std::string title_;
    std::string detail_;
};

// --- preferences window --------------------------------------------------------------------------

/// Language names are written in their own language, on purpose.
const std::vector<std::pair<std::string, std::string>>& languages()
{
    static const std::vector<std::pair<std::string, std::string>> list{
        {"", ""}, {"en", "English"}, {"fr", "Français"}};
    return list;
}

class PreferencesWindow : public BWindow {
public:
    PreferencesWindow(BMessenger owner, const Settings& settings, BRect parentFrame)
        : BWindow(BRect(0, 0, 480, 200), _("Preferences"), B_TITLED_WINDOW,
                  B_NOT_ZOOMABLE | B_NOT_RESIZABLE | B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS |
                      B_CLOSE_ON_ESCAPE),
          owner_(std::move(owner))
    {
        dirLabel_ = label(settings.effectiveDownloadDir().string());
        dirLabel_->SetTruncation(B_TRUNCATE_MIDDLE);
        dirLabel_->SetExplicitMinSize(BSize(240, B_SIZE_UNSET));

        auto* menu = new BPopUpMenu("language");
        for (std::size_t i = 0; i < languages().size(); ++i) {
            auto* message = new BMessage(kMsgSetLanguage);
            message->AddString("language", languages()[i].first.c_str());
            auto* item =
                new BMenuItem(i == 0 ? _("System language") : languages()[i].second.c_str(), message);
            item->SetMarked(languages()[i].first == settings.language);
            menu->AddItem(item);
        }
        auto* languageField = new BMenuField(nullptr, _("Language"), menu);
        restartNote_ = label(_("The new language is used the next time OpenPU starts."));
        restartNote_->SetHighColor(tint_color(ui_color(B_PANEL_TEXT_COLOR), B_LIGHTEN_1_TINT));

        autoCheck_ = new BCheckBox(nullptr, _("Check for a new version of OpenPU at startup"),
                                   new BMessage(kMsgSetAutoCheck));
        autoCheck_->SetValue(settings.checkAppUpdates ? B_CONTROL_ON : B_CONTROL_OFF);

        BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
            .SetInsets(B_USE_WINDOW_INSETS)
            .AddGrid(B_USE_DEFAULT_SPACING, B_USE_DEFAULT_SPACING)
                .Add(label(_("Download folder")), 0, 0)
                .Add(dirLabel_, 1, 0)
                .Add(button(_("Change…"), kMsgChooseFolder), 2, 0)
                .Add(languageField->CreateLabelLayoutItem(), 0, 1)
                .Add(languageField->CreateMenuBarLayoutItem(), 1, 1, 2, 1)
                .Add(restartNote_, 1, 2, 2, 1)
            .End()
            .Add(autoCheck_)
        .End();
        restartNote_->Hide();
        CenterIn(parentFrame);
    }

    void MessageReceived(BMessage* message) override
    {
        switch (message->what) {
        case kMsgChooseFolder:
            owner_.SendMessage(message);
            break;
        case kMsgSetLanguage:
            setVisible(restartNote_, true);
            owner_.SendMessage(message);
            break;
        case kMsgSetAutoCheck: {
            BMessage forward(kMsgSetAutoCheck);
            forward.AddBool("value", autoCheck_->Value() == B_CONTROL_ON);
            owner_.SendMessage(&forward);
            break;
        }
        case kMsgActivate:
            Activate();
            break;
        case kMsgFolderChanged:
            if (const char* path = message->GetString("path", nullptr))
                dirLabel_->SetText(path);
            break;
        default:
            BWindow::MessageReceived(message);
        }
    }

private:
    BMessenger owner_;
    BStringView* dirLabel_ = nullptr;
    BStringView* restartNote_ = nullptr;
    BCheckBox* autoCheck_ = nullptr;
};

} // namespace

// -------------------------------------------------------------------------------------------------

MainWindow::MainWindow(std::string language)
    : BWindow(BRect(0, 0, 640, 480), "OpenPU", B_TITLED_WINDOW,
              B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS | B_QUIT_ON_WINDOW_CLOSE),
      language_(std::move(language)),
      transport_(makeCurlTransport()),
      api_(std::make_unique<ApiClient>(*transport_, ApiConfig::fromEnvironment())),
      store_(paths::configDir() / "vehicles.json"),
      settingsFile_(paths::configDir() / "config.json")
{
    ui_.setTarget(BMessenger(this));

    std::string loadError;
    try {
        store_.load();
        settings_ = Settings::load(settingsFile_);
    } catch (const StorageError& e) {
        // Keep going with empty data, but never overwrite the unreadable file silently.
        loadError = e.what();
    }

    auto* menuBar = new BMenuBar("menu");
    auto* appMenu = new BMenu("OpenPU");
    appMenu->AddItem(new BMenuItem(_("About OpenPU"), new BMessage(kMsgAbout)));
    appMenu->AddSeparatorItem();
    appMenu->AddItem(new BMenuItem(_("Preferences"), new BMessage(kMsgPreferences), ','));
    appMenu->AddItem(new BMenuItem(_("Check for a new version of OpenPU"), new BMessage(kMsgCheckAppUpdate)));
    appMenu->AddSeparatorItem();
    appMenu->AddItem(new BMenuItem(_("Quit"), new BMessage(B_QUIT_REQUESTED), 'Q'));
    menuBar->AddItem(appMenu);

    cards_ = new BCardView("pages");
    cards_->AddChild(buildVehiclesPage());
    cards_->AddChild(buildAddPage());
    cards_->AddChild(buildUpdatesPage());
    cards_->AddChild(buildDownloadPage());
    cards_->AddChild(buildUsbPage());
    cards_->AddChild(buildWritePage());
    cards_->AddChild(buildDonePage());

    BLayoutBuilder::Group<>(this, B_VERTICAL, 0).Add(menuBar).Add(cards_).End();

    refreshVehicles();
    show(Vehicles);
    ResizeTo(600, 460);
    CenterOnScreen();

    if (!loadError.empty())
        ui_.post([this, loadError] { showError(_("Your saved data cannot be read"), loadError); });
    if (settings_.checkAppUpdates)
        checkAppUpdate(false);
}

MainWindow::~MainWindow()
{
    cancel_.cancel();
    joinWorker();
    if (updateThread_.joinable())
        updateThread_.join();
    delete folderPanel_;
}

bool MainWindow::QuitRequested()
{
    cancel_.cancel();
    joinWorker();
    if (preferences_.IsValid())
        preferences_.SendMessage(B_QUIT_REQUESTED);
    return true;
}

void MainWindow::MessageReceived(BMessage* message)
{
    switch (message->what) {
    case UiQueue::kMessage: ui_.drain(); break;

    case kMsgAbout: showAbout(); break;
    case kMsgPreferences: showPreferences(); break;
    case kMsgCheckAppUpdate: checkAppUpdate(true); break;
    case kMsgSetLanguage:
        settings_.language = message->GetString("language", "");
        saveSettings();
        break;
    case kMsgSetAutoCheck:
        settings_.checkAppUpdates = message->GetBool("value", true);
        saveSettings();
        break;

    case kMsgVehicleSelected: onVehicleSelected(); break;
    case kMsgAddVehicle:
        vinEntry_->SetText("");
        nameEntry_->SetText("");
        addStatus_->SetText("");
        addConfirm_->SetEnabled(false);
        show(Add);
        vinEntry_->MakeFocus(true);
        break;
    case kMsgRemoveVehicle: onRemoveVehicle(); break;
    case kMsgCheckUpdates: onCheckUpdates(); break;
    case kMsgBack: show(Vehicles); break;

    case kMsgVinChanged: addConfirm_->SetEnabled(isValidVin(normalizeVin(vinEntry_->Text()))); break;
    case kMsgVinEntered: nameEntry_->MakeFocus(true); break;
    case kMsgAddConfirm: onAddVehicle(); break;

    case kMsgUpdateToggled: updateDownloadButton(); break;
    case kMsgChooseFolder: onChooseFolder(); break;
    case kMsgFolderChosen: onFolderChosen(message); break;
    case kMsgDownload: onStartDownload(); break;
    case kMsgGuide: openGuide(); break;
    case kMsgStop:
        cancel_.cancel();
        cancelDownload_->SetEnabled(false);
        cancelWrite_->SetEnabled(false);
        break;

    case kMsgDriveSelected:
        selectedDrive_ = message->GetInt32("index", -1);
        onDriveSelected();
        break;
    case kMsgRefreshDrives: refreshDrives(); break;
    case kMsgPrepare: onPrepareUsb(); break;
    case kMsgFinish: show(Vehicles); break;

    default: BWindow::MessageReceived(message);
    }
}

// --- OpenPU's own updates ------------------------------------------------------------------------

void MainWindow::checkAppUpdate(bool manual)
{
    if (updateCheckRunning_)
        return;
    if (updateThread_.joinable())
        updateThread_.join();
    updateCheckRunning_ = true;
    updateThread_ = std::thread([this, manual] {
        std::optional<AppRelease> release;
        std::string error;
        try {
            release = checkForNewerRelease(*transport_, AppUpdateConfig::fromEnvironment(), version());
        } catch (const std::exception& e) {
            error = e.what();
        }
        ui_.post([this, manual, release, error] {
            updateCheckRunning_ = false;
            if (release) {
                offerAppUpdate(*release);
            } else if (manual && error.empty()) {
                makeAlert(_("OpenPU is up to date"), compose(_("Version %1 is the latest version."), {version()}),
                          "OK")
                    ->Go(nullptr);
            } else if (manual) {
                showError(_("Cannot check for a new version"), error);
            }
            // An automatic check fails silently: being offline must not bother the user.
        });
    });
}

void MainWindow::offerAppUpdate(const AppRelease& release)
{
    std::string detail =
        compose(_("You are using version %1. Do you want to download the new version?"), {version()});
    if (!release.notes.empty())
        detail += "\n\n" + release.notes;
    if (ask(compose(_("OpenPU %1 is available"), {release.version.toString()}), detail, _("Later"),
            _("Download")) == 1)
        openUrl(release.pageUrl);
}

// --- preferences, about --------------------------------------------------------------------------

void MainWindow::showPreferences()
{
    if (preferences_.IsValid()) {
        preferences_.SendMessage(kMsgActivate);
        return;
    }
    auto* window = new PreferencesWindow(BMessenger(this), settings_, Frame());
    preferences_ = BMessenger(window);
    window->Show();
}

void MainWindow::showAbout()
{
    auto* about = new BAboutWindow("OpenPU", kSignature);
    about->SetVersion(versionDescription());
    about->AddDescription(_("Download Peugeot head unit updates (system and navigation map) and prepare the USB "
                            "stick, on Linux and Haiku.\n\nIndependent project, not affiliated with Stellantis or "
                            "Peugeot."));
    // Not AddCopyright(): it appends "All Rights Reserved", which an MIT-licensed project is not.
    about->AddText("© 2026 yann64 and the OpenPU contributors");
    const char* license[] = {"MIT", nullptr};
    about->AddText(_("License"), license);
    const char* source[] = {"https://github.com/yann64/openpu", nullptr};
    about->AddText(_("Source code"), source);
    about->Show();
}

void MainWindow::saveSettings()
{
    try {
        settings_.save(settingsFile_);
    } catch (const StorageError& e) {
        showError(_("Cannot save the settings"), e.what());
    }
}

void MainWindow::saveVehicles()
{
    try {
        store_.save();
    } catch (const StorageError& e) {
        showError(_("Cannot save the vehicle list"), e.what());
    }
}

void MainWindow::openGuide()
{
    if (current_)
        openUrl(guideUrl(current_->guideKey, language_));
}

// --- navigation and threads ----------------------------------------------------------------------

void MainWindow::show(Page page)
{
    cards_->CardLayout()->SetVisibleItem(static_cast<int32>(page));
    switch (page) {
    case Vehicles: SetDefaultButton(checkButton_); break;
    case Add: SetDefaultButton(addConfirm_); break;
    case Updates: SetDefaultButton(downloadButton_); break;
    case Done: SetDefaultButton(doneButton_); break;
    case Download:
    case Usb: // erasing a stick must never be the default action
    case Write: SetDefaultButton(nullptr); break;
    }
}

template <typename F>
void MainWindow::runAsync(F&& work)
{
    joinWorker();
    cancel_.reset();
    worker_ = std::thread(std::forward<F>(work));
}

void MainWindow::joinWorker()
{
    if (worker_.joinable())
        worker_.join();
}

void MainWindow::showError(const std::string& title, const std::string& detail)
{
    makeAlert(title, detail, "OK", nullptr, B_WARNING_ALERT)->Go(nullptr);
}

// --- vehicles ------------------------------------------------------------------------------------

BView* MainWindow::buildVehiclesPage()
{
    vehiclesEmpty_ = prose(_("Add your vehicle with its VIN (17 characters, on the registration document, field E)."));
    vehicleList_ = new BListView("vehicles");
    vehicleList_->SetSelectionMessage(new BMessage(kMsgVehicleSelected));
    vehicleList_->SetInvocationMessage(new BMessage(kMsgCheckUpdates)); // double-click or Enter
    auto* scroll = new BScrollView("scroll", vehicleList_, 0, false, true);

    removeButton_ = button(_("Remove"), kMsgRemoveVehicle);
    checkButton_ = button(_("Check for updates"), kMsgCheckUpdates);

    auto* view = new BView("vehiclesPage", 0);
    BLayoutBuilder::Group<>(view, B_VERTICAL, B_USE_DEFAULT_SPACING)
        .SetInsets(B_USE_WINDOW_INSETS)
        .Add(heading(_("My vehicles")))
        .Add(vehiclesEmpty_)
        .Add(scroll, 10.0F)
        .AddGroup(B_HORIZONTAL)
            .AddGlue()
            .Add(button(_("Add a vehicle"), kMsgAddVehicle))
            .Add(removeButton_)
            .Add(checkButton_)
        .End()
    .End();
    return view;
}

void MainWindow::refreshVehicles()
{
    while (BListItem* item = vehicleList_->RemoveItem(static_cast<int32>(0)))
        delete item;
    for (const auto& v : store_.all()) {
        std::string detail = v.vin + "  ·  " + headUnitText(v);
        if (hasPendingFiles(v))
            detail += std::string("  ·  ") + _("download not finished");
        vehicleList_->AddItem(new VehicleItem(v.name.empty() ? v.vin : v.name, detail));
    }
    setVisible(vehiclesEmpty_, store_.all().empty());
    onVehicleSelected();
}

std::optional<Vehicle> MainWindow::selectedVehicle() const
{
    const int32 index = vehicleList_->CurrentSelection();
    if (index < 0 || static_cast<std::size_t>(index) >= store_.all().size())
        return std::nullopt;
    return store_.all()[static_cast<std::size_t>(index)];
}

void MainWindow::onVehicleSelected()
{
    const bool selected = vehicleList_->CurrentSelection() >= 0;
    removeButton_->SetEnabled(selected);
    checkButton_->SetEnabled(selected);
}

void MainWindow::onRemoveVehicle()
{
    const auto v = selectedVehicle();
    if (!v)
        return;
    if (ask(compose(_("Remove %1?"), {v->name.empty() ? v->vin : v->name}),
            _("Downloaded files that were not written to a USB stick yet are deleted too."), _("Cancel"), _("Remove"),
            true) != 1)
        return;
    std::error_code ec;
    for (const auto& f : {v->pendingFirmware, v->pendingMap, v->pendingLicense})
        if (!f.empty())
            fs::remove(f, ec);
    store_.remove(v->vin);
    saveVehicles();
    refreshVehicles();
}

// --- add vehicle ---------------------------------------------------------------------------------

BView* MainWindow::buildAddPage()
{
    vinEntry_ = new BTextControl(nullptr, _("VIN"), "", new BMessage(kMsgVinEntered));
    vinEntry_->SetModificationMessage(new BMessage(kMsgVinChanged));
    vinEntry_->TextView()->SetMaxBytes(25);
    nameEntry_ = new BTextControl(nullptr, _("Name"), "", new BMessage(kMsgAddConfirm));
    addStatus_ = label();
    addConfirm_ = button(_("Add"), kMsgAddConfirm);
    addConfirm_->SetEnabled(false);

    auto* view = new BView("addPage", 0);
    BLayoutBuilder::Group<>(view, B_VERTICAL, B_USE_DEFAULT_SPACING)
        .SetInsets(B_USE_WINDOW_INSETS)
        .Add(heading(_("Add a vehicle")))
        .Add(prose(_("The VIN (vehicle identification number) is written in field E of the registration document "
                     "and at the bottom of the windscreen.")))
        .AddGrid(B_USE_DEFAULT_SPACING, B_USE_SMALL_SPACING)
            .AddTextControl(vinEntry_, 0, 0)
            .AddTextControl(nameEntry_, 0, 1)
        .End()
        .Add(addStatus_)
        .AddGlue()
        .AddGroup(B_HORIZONTAL)
            .Add(button(_("Back"), kMsgBack))
            .AddGlue()
            .Add(addConfirm_)
        .End()
    .End();
    return view;
}

void MainWindow::onAddVehicle()
{
    const std::string vin = normalizeVin(vinEntry_->Text());
    if (!isValidVin(vin)) {
        addStatus_->SetText(_("A VIN has 17 characters and starts with VF3 or VR3."));
        return;
    }
    const std::string name = nameEntry_->Text();
    addConfirm_->SetEnabled(false);
    addStatus_->SetText(_("Checking the vehicle…"));
    runAsync([this, vin, name] {
        std::optional<VehicleCheck> check;
        std::string error;
        try {
            check = api_->checkVehicle(vin);
        } catch (const ApiError& e) {
            error = apiErrorText(e);
        }
        ui_.post([this, vin, name, check, error] {
            addConfirm_->SetEnabled(true);
            if (!check) {
                addStatus_->SetText(error.c_str());
                return;
            }
            if (!check->exists) {
                addStatus_->SetText(_("This vehicle is unknown to the update service."));
                return;
            }
            if (check->type == HeadUnitType::Unknown) {
                addStatus_->SetText(_("This vehicle has no head unit that can be updated with a USB stick."));
                return;
            }
            Vehicle v;
            if (const Vehicle* existing = store_.find(vin))
                v = *existing;
            v.vin = vin;
            v.name = name.empty() ? (v.name.empty() ? vin : v.name) : name;
            v.type = check->type;
            v.guideKey = check->guideKey;
            store_.upsert(v);
            saveVehicles();
            refreshVehicles();
            show(Vehicles);
        });
    });
}

// --- updates -------------------------------------------------------------------------------------

BView* MainWindow::buildUpdatesPage()
{
    updatesTitle_ = heading("");
    updatesStatus_ = prose();
    firmwareCheck_ = new BCheckBox(nullptr, "", new BMessage(kMsgUpdateToggled));
    mapCheck_ = new BCheckBox(nullptr, "", new BMessage(kMsgUpdateToggled));
    // A check box is not wider than its label by default, which would cap the width of the window.
    for (BCheckBox* check : {firmwareCheck_, mapCheck_})
        check->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    downloadDirLabel_ = label();
    downloadDirLabel_->SetTruncation(B_TRUNCATE_MIDDLE);
    downloadDirLabel_->SetExplicitMinSize(BSize(200, B_SIZE_UNSET));
    guideButton_ = button(_("Installation guide"), kMsgGuide);
    downloadButton_ = button(_("Download"), kMsgDownload);

    auto* view = new BView("updatesPage", 0);
    BLayoutBuilder::Group<>(view, B_VERTICAL, B_USE_DEFAULT_SPACING)
        .SetInsets(B_USE_WINDOW_INSETS)
        .Add(updatesTitle_)
        .Add(updatesStatus_)
        .Add(firmwareCheck_)
        .Add(mapCheck_)
        .AddStrut(B_USE_DEFAULT_SPACING)
        .AddGroup(B_HORIZONTAL)
            .Add(new BStringView(nullptr, _("Download folder:")))
            .Add(downloadDirLabel_)
            .Add(button(_("Change…"), kMsgChooseFolder))
        .End()
        .AddGlue()
        .AddGroup(B_HORIZONTAL)
            .Add(button(_("Back"), kMsgBack))
            .AddGlue()
            .Add(guideButton_)
            .Add(downloadButton_)
        .End()
    .End();
    return view;
}

void MainWindow::updateDownloadDirLabel() // also refreshes the open preferences window
{
    const std::string dir = settings_.effectiveDownloadDir().string();
    downloadDirLabel_->SetText(dir.c_str());
    if (preferences_.IsValid()) {
        BMessage message(kMsgFolderChanged);
        message.AddString("path", dir.c_str());
        preferences_.SendMessage(&message);
    }
}

void MainWindow::onCheckUpdates()
{
    const auto selected = selectedVehicle();
    if (!selected)
        return;
    const Vehicle& vehicle = *selected;
    current_ = vehicle;
    updatesTitle_->SetText(((vehicle.name.empty() ? vehicle.vin : vehicle.name) + "  ·  " + headUnitText(vehicle)).c_str());
    setText(updatesStatus_, _("Looking for updates…"));
    setVisible(firmwareCheck_, false);
    setVisible(mapCheck_, false);
    downloadButton_->SetEnabled(false);
    setVisible(guideButton_, !guideUrl(vehicle.guideKey, language_).empty());
    updateDownloadDirLabel();
    show(Updates);

    runAsync([this, vin = vehicle.vin, type = vehicle.type] {
        std::optional<AvailableUpdates> updates;
        std::string error;
        try {
            updates = api_->getUpdates(vin, type);
        } catch (const ApiError& e) {
            error = apiErrorText(e);
        }
        ui_.post([this, vin, updates, error] {
            if (!current_ || current_->vin != vin)
                return; // the user went back and picked another vehicle meanwhile
            if (!updates) {
                setText(updatesStatus_, error);
                return;
            }
            showUpdates(*updates);
        });
    });
}

void MainWindow::showUpdates(const AvailableUpdates& updates)
{
    updates_ = updates;
    if (!updates.firmware && !updates.map) {
        setText(updatesStatus_, _("No update is available: your head unit is up to date."));
        return;
    }
    setText(updatesStatus_, _("Select the updates to download:"));
    if (updates.firmware) {
        firmwareCheck_->SetLabel((std::string(_("System (firmware)")) + " — " + updateText(*updates.firmware)).c_str());
        firmwareCheck_->SetValue(B_CONTROL_ON);
        firmwareCheck_->SetEnabled(true);
    } else {
        // No firmware update for this head unit (e.g. updateRequestResult != "OK") while a map
        // update is available: say so explicitly instead of silently hiding the checkbox.
        firmwareCheck_->SetLabel(_("No firmware update is available."));
        firmwareCheck_->SetValue(B_CONTROL_OFF);
        firmwareCheck_->SetEnabled(false);
    }
    setVisible(firmwareCheck_, true);
    if (updates.map) {
        mapCheck_->SetLabel((std::string(_("Navigation map")) + " — " + updateText(*updates.map)).c_str());
        mapCheck_->SetValue(B_CONTROL_ON);
        mapCheck_->SetEnabled(true);
    } else {
        mapCheck_->SetLabel(_("No navigation map update is available."));
        mapCheck_->SetValue(B_CONTROL_OFF);
        mapCheck_->SetEnabled(false);
    }
    setVisible(mapCheck_, true);
    updateDownloadButton();
}

void MainWindow::updateDownloadButton()
{
    const bool firmware = !firmwareCheck_->IsHidden(firmwareCheck_) && firmwareCheck_->Value() == B_CONTROL_ON;
    const bool map = !mapCheck_->IsHidden(mapCheck_) && mapCheck_->Value() == B_CONTROL_ON;
    downloadButton_->SetEnabled(firmware || map);
}

void MainWindow::onChooseFolder()
{
    if (folderPanel_ == nullptr) {
        BMessenger target(this);
        folderPanel_ = new BFilePanel(B_OPEN_PANEL, &target, nullptr, B_DIRECTORY_NODE, false,
                                      new BMessage(kMsgFolderChosen), nullptr, true, true);
        folderPanel_->SetButtonLabel(B_DEFAULT_BUTTON, _("Select"));
        folderPanel_->Window()->SetTitle(_("Download folder"));
    }
    std::error_code ec;
    fs::path start = settings_.effectiveDownloadDir();
    if (!fs::is_directory(start, ec))
        start = start.parent_path();
    folderPanel_->SetPanelDirectory(start.string().c_str());
    folderPanel_->Show();
}

void MainWindow::onFolderChosen(BMessage* message)
{
    entry_ref ref;
    if (message->FindRef("refs", &ref) != B_OK)
        return;
    BPath path(&ref);
    if (path.InitCheck() != B_OK)
        return;
    settings_.downloadDir = path.Path();
    saveSettings();
    updateDownloadDirLabel();
}

void MainWindow::onStartDownload()
{
    DownloadPlan plan;
    if (!firmwareCheck_->IsHidden(firmwareCheck_) && firmwareCheck_->Value() == B_CONTROL_ON)
        plan.firmware = updates_.firmware;
    if (!mapCheck_->IsHidden(mapCheck_) && mapCheck_->Value() == B_CONTROL_ON)
        plan.map = updates_.map;
    plan.dir = settings_.effectiveDownloadDir();

    std::error_code ec;
    fs::create_directories(plan.dir, ec);
    const auto space = fs::space(plan.dir, ec);
    if (!ec && space.available < plan.requiredSpace()) {
        const std::string detail = compose(
            _("%1 are needed in %2 but only %3 are free. If a previous download of these files is already in this "
              "folder, it will be resumed and may fit."),
            {formatSize(plan.requiredSpace()), plan.dir.string(), formatSize(space.available)});
        if (ask(_("Not enough free space"), detail, _("Cancel"), _("Download anyway"), true) != 1)
            return;
    }
    startDownload(plan);
}

// --- download ------------------------------------------------------------------------------------

BView* MainWindow::buildDownloadPage()
{
    licenseLabel_ = label();
    firmwareBar_ = new BStatusBar("firmware");
    mapBar_ = new BStatusBar("map");
    etaLabel_ = label();
    cancelDownload_ = button(_("Stop"), kMsgStop);

    auto* note = prose(_("You can close the application: the download will resume where it stopped next time."));
    auto* view = new BView("downloadPage", 0);
    BLayoutBuilder::Group<>(view, B_VERTICAL, B_USE_DEFAULT_SPACING)
        .SetInsets(B_USE_WINDOW_INSETS)
        .Add(heading(_("Downloading")))
        .Add(note)
        .Add(licenseLabel_)
        .Add(firmwareBar_)
        .Add(mapBar_)
        .Add(etaLabel_)
        .AddGlue()
        .AddGroup(B_HORIZONTAL)
            .AddGlue()
            .Add(cancelDownload_)
        .End()
    .End();
    return view;
}

void MainWindow::startDownload(const DownloadPlan& plan)
{
    setVisible(licenseLabel_, plan.firmware.has_value() && !plan.firmware->licenseUrl.empty());
    licenseLabel_->SetText((std::string(_("License")) + " — " + _("waiting")).c_str());
    setVisible(firmwareBar_, plan.firmware.has_value());
    if (plan.firmware)
        firmwareBar_->Reset((std::string(_("System (firmware)")) + " — " + plan.firmware->version).c_str());
    setVisible(mapBar_, plan.map.has_value());
    if (plan.map)
        mapBar_->Reset((std::string(_("Navigation map")) + " — " + plan.map->version).c_str());
    etaLabel_->SetText(_("Connecting…"));
    cancelDownload_->SetEnabled(true);
    show(Download);

    runAsync([this, plan] {
        Downloader downloader(*transport_);
        std::optional<DownloadedFiles> files;
        std::string error;
        bool cancelled = false;
        try {
            files = downloadUpdates(
                downloader, plan, [this](const JobProgress& p) { ui_.post([this, p] { onDownloadProgress(p); }); },
                &cancel_);
        } catch (const Cancelled&) {
            cancelled = true;
        } catch (const DownloadError& e) {
            error = e.kind() == DownloadError::Kind::Disk ? compose(_("Cannot write the file: %1"), {e.what()})
                                                          : compose(_("The download failed: %1"), {e.what()});
        }
        ui_.post([this, files, error, cancelled] {
            if (files) {
                onDownloaded(*files);
                return;
            }
            // Partial files stay in the download folder; the next download resumes them.
            if (!cancelled)
                showError(_("Download interrupted"),
                          error + "\n\n" + _("The files already downloaded are kept; start again to resume."));
            show(Vehicles);
        });
    });
}

void MainWindow::onDownloadProgress(const JobProgress& p)
{
    if (p.item == DownloadItem::License) {
        licenseLabel_->SetText((std::string(_("License")) + " — " + _("done")).c_str());
        return;
    }
    BStatusBar* bar = p.item == DownloadItem::Firmware ? firmwareBar_ : mapBar_;
    const auto& d = p.progress;
    bar->SetTo(percent(d.done, d.total), nullptr, (formatSize(d.done) + " / " + formatSize(d.total)).c_str());
    std::string eta;
    if (const auto remaining = d.remaining())
        eta = compose(_("Time left: %1"), {formatDuration(*remaining)});
    if (d.attempt > 0)
        eta += "  " + compose(_("(connection lost, attempt %1)"), {std::to_string(d.attempt)});
    etaLabel_->SetText(eta.c_str());
}

void MainWindow::onDownloaded(const DownloadedFiles& files)
{
    files_ = files;
    if (current_) {
        Vehicle v = *current_;
        v.pendingFirmware = files.firmware ? files.firmware->string() : "";
        v.pendingMap = files.map ? files.map->string() : "";
        v.pendingLicense = files.license ? files.license->string() : "";
        current_ = v;
        store_.upsert(v);
        saveVehicles();
        refreshVehicles();
    }
    enterUsbPage();
}

// --- USB -----------------------------------------------------------------------------------------

BView* MainWindow::buildUsbPage()
{
    usbInfo_ = prose();
    driveMenu_ = new BPopUpMenu(_("No USB stick found. Plug one in, then refresh."));
    driveField_ = new BMenuField("drive", nullptr, driveMenu_);
    usbStatus_ = label();
    prepareButton_ = button(_("Erase and write"), kMsgPrepare);

    auto* view = new BView("usbPage", 0);
    BLayoutBuilder::Group<>(view, B_VERTICAL, B_USE_DEFAULT_SPACING)
        .SetInsets(B_USE_WINDOW_INSETS)
        .Add(heading(_("Prepare the USB stick")))
        .Add(usbInfo_)
        .AddGroup(B_HORIZONTAL)
            .Add(driveField_, 10.0F)
            .Add(button(_("Refresh"), kMsgRefreshDrives))
        .End()
        .Add(usbStatus_)
        .AddGlue()
        .AddGroup(B_HORIZONTAL)
            .Add(button(_("Back"), kMsgBack))
            .AddGlue()
            .Add(prepareButton_)
        .End()
    .End();
    return view;
}

void MainWindow::enterUsbPage()
{
    setText(usbInfo_, _("Computing the required size…"));
    prepareButton_->SetEnabled(false);
    show(Usb);
    const UsbWritePlan plan = files_.writePlan();
    runAsync([this, plan] {
        std::uint64_t size = 0;
        std::string error;
        try {
            size = plan.payloadSize();
        } catch (const ArchiveError& e) {
            error = e.what();
        }
        ui_.post([this, size, error] {
            if (!error.empty()) {
                showError(_("A downloaded file is damaged"), error + "\n\n" + _("Download the update again."));
                files_.remove();
                show(Vehicles);
                return;
            }
            payload_ = size;
            setText(usbInfo_,
                    compose(_("Plug in a USB stick of at least %1. It will be completely erased and formatted (FAT32)."),
                            {std::to_string(minimumStickSize(size) / 1000000000ULL) + " GB"}));
            refreshDrives();
        });
    });
}

void MainWindow::refreshDrives()
{
    drives_.clear();
    usbStatus_->SetText("");
    try {
        if (!usb_)
            usb_ = makeUsbBackend();
        drives_ = usb_->list();
    } catch (const UsbError& e) {
        usbStatus_->SetText((std::string(_("USB drives cannot be listed: ")) + e.what()).c_str());
    }
    while (BMenuItem* item = driveMenu_->RemoveItem(static_cast<int32>(0)))
        delete item;
    for (std::size_t i = 0; i < drives_.size(); ++i) {
        const auto& d = drives_[i];
        std::string text = d.description();
        if (d.size < withMargin(payload_))
            text += std::string("  — ") + _("too small");
        auto* message = new BMessage(kMsgDriveSelected);
        message->AddInt32("index", static_cast<int32>(i));
        driveMenu_->AddItem(new BMenuItem(text.c_str(), message));
    }
    selectedDrive_ = drives_.empty() ? -1 : 0;
    if (drives_.empty()) {
        // An empty pop-up menu shows its own name: the "no stick" hint.
        driveField_->MenuItem()->SetLabel(_("No USB stick found. Plug one in, then refresh."));
    } else {
        driveMenu_->ItemAt(0)->SetMarked(true);
    }
    onDriveSelected();
}

void MainWindow::onDriveSelected()
{
    const bool valid = selectedDrive_ >= 0 && static_cast<std::size_t>(selectedDrive_) < drives_.size();
    const bool ok = valid && drives_[static_cast<std::size_t>(selectedDrive_)].size >= withMargin(payload_);
    prepareButton_->SetEnabled(ok);
    if (valid)
        usbStatus_->SetText(ok ? "" : _("This USB stick is too small."));
}

void MainWindow::onPrepareUsb()
{
    if (selectedDrive_ < 0 || static_cast<std::size_t>(selectedDrive_) >= drives_.size())
        return;
    const UsbDrive drive = drives_[static_cast<std::size_t>(selectedDrive_)];
    if (ask(compose(_("Erase %1?"), {drive.description()}), _("Everything on this USB stick will be lost."),
            _("Cancel"), _("Erase and write"), true) == 1)
        startWrite(drive);
}

// --- writing -------------------------------------------------------------------------------------

BView* MainWindow::buildWritePage()
{
    writeBar_ = new BStatusBar("write");
    writeDetail_ = label();
    writeDetail_->SetTruncation(B_TRUNCATE_BEGINNING);
    writeDetail_->SetHighColor(tint_color(ui_color(B_PANEL_TEXT_COLOR), B_LIGHTEN_1_TINT));
    cancelWrite_ = button(_("Stop"), kMsgStop);

    auto* view = new BView("writePage", 0);
    BLayoutBuilder::Group<>(view, B_VERTICAL, B_USE_DEFAULT_SPACING)
        .SetInsets(B_USE_WINDOW_INSETS)
        .Add(heading(_("Writing the USB stick")))
        .Add(prose(_("Do not unplug the USB stick.")))
        .Add(writeBar_)
        .Add(writeDetail_)
        .AddGlue()
        .AddGroup(B_HORIZONTAL)
            .AddGlue()
            .Add(cancelWrite_)
        .End()
    .End();
    return view;
}

void MainWindow::startWrite(const UsbDrive& drive)
{
    writeBar_->Reset(_("Checking the downloaded files…"));
    writeDetail_->SetText("");
    cancelWrite_->SetEnabled(true);
    show(Write);
    const UsbWritePlan plan = files_.writePlan();
    runAsync([this, drive, plan] {
        std::string error;
        bool cancelled = false;
        bool corrupt = false;
        try {
            writeToUsb(*usb_, drive, drive.label, plan,
                       [this](const UsbProgress& p) { ui_.post([this, p] { onWriteProgress(p); }); }, &cancel_);
        } catch (const Cancelled&) {
            cancelled = true;
        } catch (const ArchiveError& e) {
            corrupt = e.kind() == ArchiveError::Kind::Corrupt;
            error = e.what();
        } catch (const UsbError& e) {
            error = e.kind() == UsbError::Kind::NotAuthorized ? std::string(_("Permission to format the USB stick was refused."))
                                                              : std::string(e.what());
        }
        ui_.post([this, error, cancelled, corrupt] {
            if (error.empty() && !cancelled) {
                onWritten();
                return;
            }
            if (corrupt) {
                showError(_("A downloaded file is damaged"), error + "\n\n" + _("Download the update again."));
                files_.remove();
                show(Vehicles);
                return;
            }
            if (!cancelled)
                showError(_("The USB stick could not be prepared"), error);
            enterUsbPage();
        });
    });
}

void MainWindow::onWriteProgress(const UsbProgress& p)
{
    const std::string count = p.archiveCount > 1 ? compose(" (%1/%2)", {std::to_string(p.archiveIndex + 1),
                                                                         std::to_string(p.archiveCount)})
                                                 : std::string();
    std::string step;
    switch (p.step) {
    case UsbStep::Verifying: step = _("Checking the downloaded files…") + count; break;
    case UsbStep::Formatting:
        writeBar_->Reset(_("Formatting the USB stick…"));
        writeDetail_->SetText("");
        return;
    case UsbStep::CopyingLicense:
        writeBar_->Reset(_("Copying the license…"));
        writeDetail_->SetText("");
        return;
    case UsbStep::Extracting: step = _("Copying the update…") + count; break;
    case UsbStep::Ejecting:
        writeBar_->Reset(_("Ejecting the USB stick…"));
        writeDetail_->SetText("");
        writeBar_->SetTo(100.0F);
        return;
    case UsbStep::Done: return;
    }
    // Reset only when the step changes, so the bar does not flicker back to zero.
    if (step != writeBar_->Label())
        writeBar_->Reset(step.c_str());
    if (p.total > 0)
        writeBar_->SetTo(percent(p.done, p.total), nullptr, (formatSize(p.done) + " / " + formatSize(p.total)).c_str());
    writeDetail_->SetText(p.detail.c_str());
}

void MainWindow::onWritten()
{
    files_.remove(); // same as the official app: the files are on the stick now
    files_ = {};
    if (current_) {
        Vehicle v = *current_;
        v.pendingFirmware.clear();
        v.pendingMap.clear();
        v.pendingLicense.clear();
        store_.upsert(v);
        saveVehicles();
        refreshVehicles();
    }
    show(Done);
}

BView* MainWindow::buildDonePage()
{
    doneButton_ = button(_("Finish"), kMsgFinish);
    auto* view = new BView("donePage", 0);
    BLayoutBuilder::Group<>(view, B_VERTICAL, B_USE_DEFAULT_SPACING)
        .SetInsets(B_USE_WINDOW_INSETS)
        .Add(heading(_("The USB stick is ready")))
        .Add(prose(_("You can unplug the USB stick. With the engine running, plug it into the vehicle and follow the "
                     "instructions on the screen. The installation can take a long time: do not stop the engine.")))
        .AddGlue()
        .AddGroup(B_HORIZONTAL)
            .AddGlue()
            .Add(button(_("Installation guide"), kMsgGuide))
            .Add(doneButton_)
        .End()
    .End();
    return view;
}

} // namespace openpu::haiku
