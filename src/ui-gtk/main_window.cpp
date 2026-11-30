// SPDX-License-Identifier: MIT
#include "main_window.hpp"

#include "openpu/archive.hpp"
#include "openpu/format.hpp"
#include "openpu/version.hpp"
#include "openpu/vin.hpp"

#include <glibmm/i18n.h>
#include <system_error>

namespace openpu::gtk {

namespace fs = std::filesystem;

namespace {

Gtk::Label* heading(const Glib::ustring& text)
{
    auto* l = Gtk::make_managed<Gtk::Label>();
    l->set_markup("<span size='x-large' weight='bold'>" + Glib::Markup::escape_text(text) + "</span>");
    l->set_xalign(0);
    return l;
}

void prose(Gtk::Label& l)
{
    l.set_wrap(true);
    l.set_xalign(0);
    l.set_max_width_chars(60);
}

Gtk::Box* buttonRow()
{
    auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 6);
    row->set_halign(Gtk::Align::END);
    row->set_valign(Gtk::Align::END);
    row->set_vexpand(true);
    return row;
}

void page(Gtk::Box& box)
{
    box.set_margin(24);
}

/// "NAC (wave 4)" style description of a head unit.
Glib::ustring headUnitText(const Vehicle& v)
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

Glib::ustring updateText(const UpdateInfo& u)
{
    return Glib::ustring::compose(_("version %1, %2"), u.version, formatSize(u.size));
}

Glib::ustring apiErrorText(const ApiError& e)
{
    switch (e.kind()) {
    case ApiError::Kind::Network:
        return _("The update server cannot be reached. Check your Internet connection.");
    case ApiError::Kind::Server:
    case ApiError::Kind::BadResponse:
        return _("The update server returned an error. Try again later.");
    case ApiError::Kind::InvalidVin:
        return _("This VIN is not valid.");
    }
    return e.what();
}

bool hasPendingFiles(const Vehicle& v)
{
    return !v.pendingFirmware.empty() || !v.pendingMap.empty();
}

} // namespace

// ---------------------------------------------------------------------------------------------

MainWindow::MainWindow()
    : transport_(makeCurlTransport()),
      api_(std::make_unique<ApiClient>(*transport_, ApiConfig::fromEnvironment())),
      store_(paths::configDir() / "vehicles.json"),
      settingsFile_(paths::configDir() / "config.json")
{
    set_title("OpenPU");
    set_default_size(640, 520);
    // Installed icon from the hicolor theme; the build tree has a copy for uninstalled runs.
    auto theme = Gtk::IconTheme::get_for_display(get_display());
    if (!theme->has_icon("io.github.openpu.OpenPU"))
        theme->add_search_path(OPENPU_BUILD_ICONDIR);
    set_icon_name("io.github.openpu.OpenPU");

    try {
        store_.load();
        settings_ = Settings::load(settingsFile_);
    } catch (const StorageError& e) {
        // Keep going with empty data, but never overwrite the unreadable file silently.
        Glib::signal_idle().connect_once([this, msg = std::string(e.what())] {
            showError(_("Your saved data cannot be read"), msg);
        });
    }

    back_.set_icon_name("go-previous-symbolic");
    back_.set_tooltip_text(_("Back"));
    back_.signal_clicked().connect([this] { show("vehicles"); });
    header_.pack_start(back_);
    auto menu = Gio::Menu::create();
    menu->append(_("Preferences"), "win.preferences");
    menu->append(_("Check for a new version of OpenPU"), "win.check-app-update");
    menu->append(_("About OpenPU"), "win.about");
    menu_.set_menu_model(menu);
    menu_.set_icon_name("open-menu-symbolic");
    menu_.set_tooltip_text(_("Menu"));
    header_.pack_end(menu_);
    add_action("preferences", [this] { showPreferences(); });
    add_action("check-app-update", [this] { checkAppUpdate(true); });
    add_action("about", [this] { showAbout(); });
    set_titlebar(header_);

    stack_.set_transition_type(Gtk::StackTransitionType::SLIDE_LEFT_RIGHT);
    set_child(stack_);

    buildVehiclesPage();
    buildAddPage();
    buildUpdatesPage();
    buildDownloadPage();
    buildUsbPage();
    buildWritePage();
    buildDonePage();

    refreshVehicles();
    show("vehicles");

    if (settings_.checkAppUpdates)
        checkAppUpdate(false);

    signal_close_request().connect(
        [this] {
            cancel_.cancel();
            joinWorker();
            return false;
        },
        false);
}

MainWindow::~MainWindow()
{
    cancel_.cancel();
    joinWorker();
    if (updateThread_.joinable())
        updateThread_.join();
}

// --- OpenPU's own updates ----------------------------------------------------------------------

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
                auto dialog = Gtk::AlertDialog::create(_("OpenPU is up to date"));
                dialog->set_detail(Glib::ustring::compose(_("Version %1 is the latest version."), version()));
                dialog->show(*this);
            } else if (manual) {
                showError(_("Cannot check for a new version"), error);
            }
            // An automatic check fails silently: being offline must not bother the user.
        });
    });
}

void MainWindow::offerAppUpdate(const AppRelease& release)
{
    auto dialog = Gtk::AlertDialog::create(
        Glib::ustring::compose(_("OpenPU %1 is available"), release.version.toString()));
    Glib::ustring detail =
        Glib::ustring::compose(_("You are using version %1. Do you want to download the new version?"), version());
    if (!release.notes.empty())
        detail += "\n\n" + release.notes;
    dialog->set_detail(detail);
    dialog->set_buttons({_("Later"), _("Download")});
    dialog->set_cancel_button(0);
    dialog->set_default_button(1);
    dialog->choose(*this, [this, dialog, url = release.pageUrl](Glib::RefPtr<Gio::AsyncResult>& result) {
        try {
            if (dialog->choose_finish(result) == 1)
                Gtk::UriLauncher::create(url)->launch(*this, {});
        } catch (const Glib::Error&) {
            // dismissed
        }
    });
}

// --- preferences -------------------------------------------------------------------------------

void MainWindow::showPreferences()
{
    auto* win = new Gtk::Window(); // NOLINT(cppcoreguidelines-owning-memory): deleted after it is hidden
    win->set_title(_("Preferences"));
    win->set_transient_for(*this);
    win->set_modal(true);
    win->set_hide_on_close(true);
    win->set_default_size(520, -1);

    auto* grid = Gtk::make_managed<Gtk::Grid>();
    grid->set_margin(24);
    grid->set_row_spacing(12);
    grid->set_column_spacing(12);

    // Download folder
    auto* dirCaption = Gtk::make_managed<Gtk::Label>(_("Download folder"));
    dirCaption->set_xalign(0);
    auto* dirLabel = Gtk::make_managed<Gtk::Label>(settings_.effectiveDownloadDir().string());
    dirLabel->set_ellipsize(Pango::EllipsizeMode::MIDDLE);
    dirLabel->set_hexpand(true);
    dirLabel->set_xalign(0);
    prefsDirLabel_ = dirLabel;
    auto* dirButton = Gtk::make_managed<Gtk::Button>(_("Change…"));
    dirButton->signal_clicked().connect([this] { onChooseFolder(); });
    grid->attach(*dirCaption, 0, 0);
    grid->attach(*dirLabel, 1, 0);
    grid->attach(*dirButton, 2, 0);

    // Language: language names are written in their own language, on purpose.
    static const std::vector<std::pair<std::string, Glib::ustring>> languages{
        {"", ""}, {"en", "English"}, {"fr", "Français"}};
    auto* langCaption = Gtk::make_managed<Gtk::Label>(_("Language"));
    langCaption->set_xalign(0);
    auto names = Gtk::StringList::create({});
    guint selected = 0;
    for (guint i = 0; i < languages.size(); ++i) {
        names->append(i == 0 ? Glib::ustring(_("System language")) : languages[i].second);
        if (languages[i].first == settings_.language)
            selected = i;
    }
    auto* langDrop = Gtk::make_managed<Gtk::DropDown>(names);
    langDrop->set_selected(selected);
    auto* restartNote = Gtk::make_managed<Gtk::Label>(_("The new language is used the next time OpenPU starts."));
    restartNote->set_xalign(0);
    restartNote->add_css_class("dim-label");
    restartNote->set_visible(false);
    langDrop->property_selected().signal_changed().connect([this, langDrop, restartNote] {
        const auto i = langDrop->get_selected();
        if (i >= languages.size())
            return;
        settings_.language = languages[i].first;
        restartNote->set_visible(true);
        try {
            settings_.save(settingsFile_);
        } catch (const StorageError& e) {
            showError(_("Cannot save the settings"), e.what());
        }
    });
    grid->attach(*langCaption, 0, 1);
    grid->attach(*langDrop, 1, 1, 2, 1);
    grid->attach(*restartNote, 1, 2, 2, 1);

    // OpenPU updates
    auto* check = Gtk::make_managed<Gtk::CheckButton>(_("Check for a new version of OpenPU at startup"));
    check->set_active(settings_.checkAppUpdates);
    check->signal_toggled().connect([this, check] {
        settings_.checkAppUpdates = check->get_active();
        try {
            settings_.save(settingsFile_);
        } catch (const StorageError& e) {
            showError(_("Cannot save the settings"), e.what());
        }
    });
    grid->attach(*check, 0, 3, 3, 1);

    win->set_child(*grid);
    win->signal_hide().connect([this, win] {
        prefsDirLabel_ = nullptr;
        // Deleting a window from its own signal handler is unsafe: do it from the main loop.
        Glib::signal_idle().connect_once([win] { delete win; }); // NOLINT(cppcoreguidelines-owning-memory)
    });
    win->present();
}

void MainWindow::show(const char* name)
{
    stack_.set_visible_child(name);
    // Going back is only possible from pages that do not run anything.
    const std::string n = name;
    back_.set_visible(n == "add" || n == "updates" || n == "usb");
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

void MainWindow::showError(const Glib::ustring& title, const Glib::ustring& detail)
{
    auto dialog = Gtk::AlertDialog::create(title);
    dialog->set_detail(detail);
    dialog->show(*this);
}

void MainWindow::showAbout()
{
    auto* about = new Gtk::AboutDialog(); // NOLINT(cppcoreguidelines-owning-memory): freed on hide
    about->set_transient_for(*this);
    about->set_modal(true);
    about->set_hide_on_close(true);
    about->set_program_name("OpenPU");
    about->set_version(versionDescription());
    about->set_logo_icon_name("io.github.openpu.OpenPU");
    about->set_comments(_("Download Peugeot head unit updates (system and navigation map) and prepare the USB "
                          "stick, on Linux and Haiku.\n\nIndependent project, not affiliated with Stellantis or "
                          "Peugeot."));
    about->set_website("https://github.com/yann64/openpu");
    about->set_license_type(Gtk::License::MIT_X11);
    about->set_copyright("© 2026 yann64 and the OpenPU contributors");
    about->set_website_label(_("Source code"));
    about->signal_hide().connect([about] {
        Glib::signal_idle().connect_once([about] { delete about; }); // NOLINT(cppcoreguidelines-owning-memory)
    });
    about->present();
}

void MainWindow::saveVehicles()
{
    try {
        store_.save();
    } catch (const StorageError& e) {
        showError(_("Cannot save the vehicle list"), e.what());
    }
}

std::string MainWindow::language() const
{
    return settings_.language.empty() ? systemLanguage() : settings_.language;
}

// --- vehicles ----------------------------------------------------------------------------------

void MainWindow::buildVehiclesPage()
{
    page(vehiclesPage_);
    vehiclesPage_.append(*heading(_("My vehicles")));

    vehiclesEmpty_.set_text(_("Add your vehicle with its VIN (17 characters, on the registration document, field E)."));
    prose(vehiclesEmpty_);
    vehiclesPage_.append(vehiclesEmpty_);

    vehicleList_.set_selection_mode(Gtk::SelectionMode::SINGLE);
    vehicleList_.set_activate_on_single_click(false); // double-click or Enter opens the updates
    vehicleList_.add_css_class("boxed-list");
    auto* scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroll->set_child(vehicleList_);
    scroll->set_vexpand(true);
    scroll->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    vehiclesPage_.append(*scroll);
    vehicleList_.signal_row_selected().connect([this](Gtk::ListBoxRow* row) {
        removeButton_.set_sensitive(row != nullptr);
        checkButton_.set_sensitive(row != nullptr);
    });
    vehicleList_.signal_row_activated().connect([this](Gtk::ListBoxRow*) { onCheckUpdates(); });

    auto* row = buttonRow();
    row->set_vexpand(false);
    addButton_.set_label(_("Add a vehicle"));
    removeButton_.set_label(_("Remove"));
    checkButton_.set_label(_("Check for updates"));
    checkButton_.add_css_class("suggested-action");
    addButton_.signal_clicked().connect([this] {
        vinEntry_.set_text("");
        nameEntry_.set_text("");
        addStatus_.set_text("");
        show("add");
        vinEntry_.grab_focus();
    });
    removeButton_.signal_clicked().connect([this] { onRemoveVehicle(); });
    checkButton_.signal_clicked().connect([this] { onCheckUpdates(); });
    row->append(addButton_);
    row->append(removeButton_);
    row->append(checkButton_);
    vehiclesPage_.append(*row);
    stack_.add(vehiclesPage_, "vehicles");
}

void MainWindow::refreshVehicles()
{
    while (auto* r = vehicleList_.get_row_at_index(0))
        vehicleList_.remove(*r);
    for (const auto& v : store_.all()) {
        auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
        box->set_margin(10);
        auto* name = Gtk::make_managed<Gtk::Label>();
        name->set_markup("<b>" + Glib::Markup::escape_text(v.name.empty() ? v.vin : v.name) + "</b>");
        name->set_xalign(0);
        auto* detail = Gtk::make_managed<Gtk::Label>();
        Glib::ustring text = v.vin + "  ·  " + headUnitText(v);
        if (hasPendingFiles(v))
            text += "  ·  " + Glib::ustring(_("download not finished"));
        detail->set_text(text);
        detail->set_xalign(0);
        detail->add_css_class("dim-label");
        box->append(*name);
        box->append(*detail);
        vehicleList_.append(*box);
    }
    const bool empty = store_.all().empty();
    vehiclesEmpty_.set_visible(empty);
    removeButton_.set_sensitive(false);
    checkButton_.set_sensitive(false);
}

std::optional<Vehicle> MainWindow::selectedVehicle() const
{
    const auto* row = vehicleList_.get_selected_row();
    if (row == nullptr)
        return std::nullopt;
    const auto index = static_cast<std::size_t>(row->get_index());
    if (index >= store_.all().size())
        return std::nullopt;
    return store_.all()[index];
}

void MainWindow::onRemoveVehicle()
{
    const auto v = selectedVehicle();
    if (!v)
        return;
    auto dialog = Gtk::AlertDialog::create(Glib::ustring::compose(_("Remove %1?"), v->name.empty() ? v->vin : v->name));
    dialog->set_detail(_("Downloaded files that were not written to a USB stick yet are deleted too."));
    dialog->set_buttons({_("Cancel"), _("Remove")});
    dialog->set_cancel_button(0);
    dialog->set_default_button(0);
    dialog->choose(*this, [this, dialog, vin = v->vin](Glib::RefPtr<Gio::AsyncResult>& result) {
        int button = 0;
        try {
            button = dialog->choose_finish(result);
        } catch (const Glib::Error&) {
            return;
        }
        if (button != 1)
            return;
        if (const Vehicle* veh = store_.find(vin)) {
            std::error_code ec;
            for (const auto& f : {veh->pendingFirmware, veh->pendingMap, veh->pendingLicense})
                if (!f.empty())
                    fs::remove(f, ec);
        }
        store_.remove(vin);
        saveVehicles();
        refreshVehicles();
    });
}

// --- add vehicle -------------------------------------------------------------------------------

void MainWindow::buildAddPage()
{
    page(addPage_);
    addPage_.append(*heading(_("Add a vehicle")));
    auto* help = Gtk::make_managed<Gtk::Label>(
        _("The VIN (vehicle identification number) is written in field E of the registration document "
          "and at the bottom of the windscreen."));
    prose(*help);
    addPage_.append(*help);

    auto* grid = Gtk::make_managed<Gtk::Grid>();
    grid->set_row_spacing(8);
    grid->set_column_spacing(12);
    auto* vinLabel = Gtk::make_managed<Gtk::Label>(_("VIN"));
    vinLabel->set_xalign(0);
    auto* nameLabel = Gtk::make_managed<Gtk::Label>(_("Name"));
    nameLabel->set_xalign(0);
    vinEntry_.set_max_length(25);
    vinEntry_.set_placeholder_text("VF3…");
    vinEntry_.set_hexpand(true);
    nameEntry_.set_placeholder_text(_("e.g. 208 or Family car"));
    grid->attach(*vinLabel, 0, 0);
    grid->attach(vinEntry_, 1, 0);
    grid->attach(*nameLabel, 0, 1);
    grid->attach(nameEntry_, 1, 1);
    addPage_.append(*grid);

    auto* status = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    status->append(addSpinner_);
    prose(addStatus_);
    status->append(addStatus_);
    addPage_.append(*status);

    auto* row = buttonRow();
    addConfirm_.set_label(_("Add"));
    addConfirm_.add_css_class("suggested-action");
    addConfirm_.signal_clicked().connect([this] { onAddVehicle(); });
    vinEntry_.signal_activate().connect([this] { nameEntry_.grab_focus(); });
    nameEntry_.signal_activate().connect([this] { onAddVehicle(); });
    vinEntry_.signal_changed().connect([this] {
        addConfirm_.set_sensitive(isValidVin(normalizeVin(vinEntry_.get_text().raw())));
    });
    addConfirm_.set_sensitive(false);
    row->append(addConfirm_);
    addPage_.append(*row);
    stack_.add(addPage_, "add");
}

void MainWindow::onAddVehicle()
{
    const std::string vin = normalizeVin(vinEntry_.get_text().raw());
    if (!isValidVin(vin)) {
        addStatus_.set_text(_("A VIN has 17 characters and starts with VF3 or VR3."));
        return;
    }
    const std::string name = nameEntry_.get_text().raw();
    addConfirm_.set_sensitive(false);
    addSpinner_.start();
    addStatus_.set_text(_("Checking the vehicle…"));
    runAsync([this, vin, name] {
        std::optional<VehicleCheck> check;
        Glib::ustring error;
        try {
            check = api_->checkVehicle(vin);
        } catch (const ApiError& e) {
            error = apiErrorText(e);
        }
        ui_.post([this, vin, name, check, error] {
            addSpinner_.stop();
            addConfirm_.set_sensitive(true);
            if (!check) {
                addStatus_.set_text(error);
                return;
            }
            if (!check->exists) {
                addStatus_.set_text(_("This vehicle is unknown to the update service."));
                return;
            }
            if (check->type == HeadUnitType::Unknown) {
                addStatus_.set_text(_("This vehicle has no head unit that can be updated with a USB stick."));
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
            show("vehicles");
        });
    });
}

// --- updates -----------------------------------------------------------------------------------

void MainWindow::buildUpdatesPage()
{
    page(updatesPage_);
    updatesTitle_.set_xalign(0);
    updatesPage_.append(updatesTitle_);

    auto* status = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    status->append(updatesSpinner_);
    prose(updatesStatus_);
    status->append(updatesStatus_);
    updatesPage_.append(*status);

    updatesPage_.append(firmwareCheck_);
    updatesPage_.append(mapCheck_);
    auto toggled = [this] {
        downloadButton_.set_sensitive((firmwareCheck_.get_visible() && firmwareCheck_.get_active()) ||
                                      (mapCheck_.get_visible() && mapCheck_.get_active()));
    };
    firmwareCheck_.signal_toggled().connect(toggled);
    mapCheck_.signal_toggled().connect(toggled);

    auto* dirRow = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* dirCaption = Gtk::make_managed<Gtk::Label>(_("Download folder:"));
    downloadDirLabel_.set_ellipsize(Pango::EllipsizeMode::MIDDLE);
    downloadDirLabel_.set_hexpand(true);
    downloadDirLabel_.set_xalign(0);
    chooseDir_.set_label(_("Change…"));
    chooseDir_.signal_clicked().connect([this] { onChooseFolder(); });
    dirRow->append(*dirCaption);
    dirRow->append(downloadDirLabel_);
    dirRow->append(chooseDir_);
    dirRow->set_margin_top(12);
    updatesPage_.append(*dirRow);

    auto* row = buttonRow();
    guideButton_.set_label(_("Installation guide"));
    guideButton_.signal_clicked().connect([this] {
        if (current_) {
            const std::string url = guideUrl(current_->guideKey, language());
            if (!url.empty())
                Gtk::UriLauncher::create(url)->launch(*this, {});
        }
    });
    downloadButton_.set_label(_("Download"));
    downloadButton_.add_css_class("suggested-action");
    downloadButton_.signal_clicked().connect([this] { onStartDownload(); });
    row->append(guideButton_);
    row->append(downloadButton_);
    updatesPage_.append(*row);
    stack_.add(updatesPage_, "updates");
}

void MainWindow::updateDownloadDirLabel() // also refreshes the open preferences window
{
    downloadDirLabel_.set_text(settings_.effectiveDownloadDir().string());
    if (prefsDirLabel_ != nullptr)
        prefsDirLabel_->set_text(settings_.effectiveDownloadDir().string());
}

void MainWindow::onCheckUpdates()
{
    const auto selected = selectedVehicle();
    if (!selected)
        return;
    const Vehicle& vehicle = *selected;
    current_ = vehicle;
    updatesTitle_.set_markup("<span size='x-large' weight='bold'>" +
                             Glib::Markup::escape_text(vehicle.name.empty() ? vehicle.vin : vehicle.name) +
                             "</span>  " + Glib::Markup::escape_text(headUnitText(vehicle)));
    updatesStatus_.set_text(_("Looking for updates…"));
    updatesSpinner_.start();
    firmwareCheck_.set_visible(false);
    mapCheck_.set_visible(false);
    downloadButton_.set_sensitive(false);
    guideButton_.set_visible(!guideUrl(vehicle.guideKey, language()).empty());
    updateDownloadDirLabel();
    show("updates");

    runAsync([this, vin = vehicle.vin, type = vehicle.type] {
        std::optional<AvailableUpdates> updates;
        Glib::ustring error;
        try {
            updates = api_->getUpdates(vin, type);
        } catch (const ApiError& e) {
            error = apiErrorText(e);
        }
        ui_.post([this, vin, updates, error] {
            if (!current_ || current_->vin != vin)
                return; // the user went back and picked another vehicle meanwhile
            updatesSpinner_.stop();
            if (!updates) {
                updatesStatus_.set_text(error);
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
        updatesStatus_.set_text(_("No update is available: your head unit is up to date."));
        return;
    }
    updatesStatus_.set_text(_("Select the updates to download:"));
    if (updates.firmware) {
        firmwareCheck_.set_label(Glib::ustring(_("System (firmware)")) + " — " + updateText(*updates.firmware));
        firmwareCheck_.set_active(true);
        firmwareCheck_.set_sensitive(true);
    } else {
        // No firmware update for this head unit (e.g. updateRequestResult != "OK") while a map
        // update is available: say so explicitly instead of silently hiding the checkbox.
        firmwareCheck_.set_label(_("No firmware update is available."));
        firmwareCheck_.set_active(false);
        firmwareCheck_.set_sensitive(false);
    }
    firmwareCheck_.set_visible(true);
    if (updates.map) {
        mapCheck_.set_label(Glib::ustring(_("Navigation map")) + " — " + updateText(*updates.map));
        mapCheck_.set_active(true);
        mapCheck_.set_sensitive(true);
    } else {
        mapCheck_.set_label(_("No navigation map update is available."));
        mapCheck_.set_active(false);
        mapCheck_.set_sensitive(false);
    }
    mapCheck_.set_visible(true);
    downloadButton_.set_sensitive(true);
}

void MainWindow::onChooseFolder()
{
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(_("Download folder"));
    dialog->set_initial_folder(Gio::File::create_for_path(settings_.effectiveDownloadDir().parent_path().string()));
    dialog->select_folder(*this, [this, dialog](Glib::RefPtr<Gio::AsyncResult>& result) {
        try {
            const auto folder = dialog->select_folder_finish(result);
            if (!folder)
                return;
            settings_.downloadDir = folder->get_path();
            settings_.save(settingsFile_);
            updateDownloadDirLabel();
        } catch (const Glib::Error&) {
            // dismissed
        } catch (const StorageError& e) {
            showError(_("Cannot save the settings"), e.what());
        }
    });
}

void MainWindow::onStartDownload()
{
    DownloadPlan plan;
    if (firmwareCheck_.get_visible() && firmwareCheck_.get_active())
        plan.firmware = updates_.firmware;
    if (mapCheck_.get_visible() && mapCheck_.get_active())
        plan.map = updates_.map;
    plan.dir = settings_.effectiveDownloadDir();

    std::error_code ec;
    fs::create_directories(plan.dir, ec);
    const auto space = fs::space(plan.dir, ec);
    if (!ec && space.available < plan.requiredSpace()) {
        auto dialog = Gtk::AlertDialog::create(_("Not enough free space"));
        dialog->set_detail(Glib::ustring::compose(
            _("%1 are needed in %2 but only %3 are free. If a previous download of these files is already in this "
              "folder, it will be resumed and may fit."),
            formatSize(plan.requiredSpace()), plan.dir.string(), formatSize(space.available)));
        dialog->set_buttons({_("Cancel"), _("Download anyway")});
        dialog->set_cancel_button(0);
        dialog->set_default_button(0);
        dialog->choose(*this, [this, dialog, plan](Glib::RefPtr<Gio::AsyncResult>& result) {
            try {
                if (dialog->choose_finish(result) == 1)
                    startDownload(plan);
            } catch (const Glib::Error&) {
                // dismissed
            }
        });
        return;
    }
    startDownload(plan);
}

// --- download ----------------------------------------------------------------------------------

void MainWindow::buildDownloadPage()
{
    page(downloadPage_);
    downloadTitle_.set_xalign(0);
    downloadPage_.append(*heading(_("Downloading")));
    auto* note = Gtk::make_managed<Gtk::Label>(
        _("You can close the application: the download will resume where it stopped next time."));
    prose(*note);
    note->add_css_class("dim-label");
    downloadPage_.append(*note);

    for (auto* l : {&licenseLabel_, &firmwareLabel_, &mapLabel_}) {
        l->set_xalign(0);
        l->set_margin_top(8);
    }
    firmwareBar_.set_show_text(true);
    mapBar_.set_show_text(true);
    downloadPage_.append(licenseLabel_);
    downloadPage_.append(firmwareLabel_);
    downloadPage_.append(firmwareBar_);
    downloadPage_.append(mapLabel_);
    downloadPage_.append(mapBar_);
    etaLabel_.set_xalign(0);
    etaLabel_.set_margin_top(8);
    downloadPage_.append(etaLabel_);

    auto* row = buttonRow();
    cancelDownload_.set_label(_("Stop"));
    cancelDownload_.signal_clicked().connect([this] {
        cancel_.cancel();
        cancelDownload_.set_sensitive(false);
    });
    row->append(cancelDownload_);
    downloadPage_.append(*row);
    stack_.add(downloadPage_, "download");
}

void MainWindow::startDownload(const DownloadPlan& plan)
{
    licenseLabel_.set_visible(plan.firmware.has_value() && !plan.firmware->licenseUrl.empty());
    licenseLabel_.set_text(Glib::ustring(_("License")) + " — " + _("waiting"));
    firmwareLabel_.set_visible(plan.firmware.has_value());
    firmwareBar_.set_visible(plan.firmware.has_value());
    if (plan.firmware)
        firmwareLabel_.set_text(Glib::ustring(_("System (firmware)")) + " — " + updateText(*plan.firmware));
    mapLabel_.set_visible(plan.map.has_value());
    mapBar_.set_visible(plan.map.has_value());
    if (plan.map)
        mapLabel_.set_text(Glib::ustring(_("Navigation map")) + " — " + updateText(*plan.map));
    firmwareBar_.set_fraction(0);
    mapBar_.set_fraction(0);
    firmwareBar_.set_text("");
    mapBar_.set_text("");
    etaLabel_.set_text(_("Connecting…"));
    cancelDownload_.set_sensitive(true);
    show("download");

    runAsync([this, plan] {
        Downloader downloader(*transport_);
        std::optional<DownloadedFiles> files;
        Glib::ustring error;
        bool cancelled = false;
        try {
            files = downloadUpdates(
                downloader, plan, [this](const JobProgress& p) { ui_.post([this, p] { onDownloadProgress(p); }); },
                &cancel_);
        } catch (const Cancelled&) {
            cancelled = true;
        } catch (const DownloadError& e) {
            error = e.kind() == DownloadError::Kind::Disk
                        ? Glib::ustring::compose(_("Cannot write the file: %1"), e.what())
                        : Glib::ustring::compose(_("The download failed: %1"), e.what());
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
            show("vehicles");
        });
    });
}

void MainWindow::onDownloadProgress(const JobProgress& p)
{
    if (p.item == DownloadItem::License) {
        licenseLabel_.set_text(Glib::ustring(_("License")) + " — " + _("done"));
        return;
    }
    Gtk::ProgressBar& bar = p.item == DownloadItem::Firmware ? firmwareBar_ : mapBar_;
    const auto& d = p.progress;
    const double fraction = d.total > 0 ? static_cast<double>(d.done) / static_cast<double>(d.total) : 0.0;
    bar.set_fraction(fraction);
    bar.set_text(formatSize(d.done) + " / " + formatSize(d.total));
    Glib::ustring eta;
    if (const auto remaining = d.remaining())
        eta = Glib::ustring::compose(_("Time left: %1"), formatDuration(*remaining));
    if (d.attempt > 0)
        eta += "  " + Glib::ustring::compose(_("(connection lost, attempt %1)"), d.attempt);
    etaLabel_.set_text(eta);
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

// --- USB ---------------------------------------------------------------------------------------

void MainWindow::buildUsbPage()
{
    page(usbPage_);
    usbPage_.append(*heading(_("Prepare the USB stick")));
    prose(usbInfo_);
    usbPage_.append(usbInfo_);

    driveModel_ = Gtk::StringList::create({});
    driveDrop_.set_model(driveModel_);
    driveDrop_.set_hexpand(true);
    driveDrop_.property_selected().signal_changed().connect([this] {
        const auto i = driveDrop_.get_selected();
        const bool ok = i < drives_.size() && drives_[i].size >= withMargin(payload_);
        prepareButton_.set_sensitive(ok);
        usbStatus_.set_text(i < drives_.size() && !ok ? _("This USB stick is too small.") : "");
    });
    auto* driveRow = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    refreshDrives_.set_icon_name("view-refresh-symbolic");
    refreshDrives_.set_tooltip_text(_("Refresh"));
    refreshDrives_.signal_clicked().connect([this] { refreshDrives(); });
    driveRow->append(driveDrop_);
    driveRow->append(refreshDrives_);
    usbPage_.append(*driveRow);
    prose(usbStatus_);
    usbPage_.append(usbStatus_);

    auto* row = buttonRow();
    prepareButton_.set_label(_("Erase and write"));
    prepareButton_.add_css_class("destructive-action");
    prepareButton_.signal_clicked().connect([this] { onPrepareUsb(); });
    row->append(prepareButton_);
    usbPage_.append(*row);
    stack_.add(usbPage_, "usb");
}

void MainWindow::enterUsbPage()
{
    usbInfo_.set_text(_("Computing the required size…"));
    prepareButton_.set_sensitive(false);
    show("usb");
    const UsbWritePlan plan = files_.writePlan();
    runAsync([this, plan] {
        std::uint64_t size = 0;
        Glib::ustring error;
        try {
            size = plan.payloadSize();
        } catch (const ArchiveError& e) {
            error = e.what();
        }
        ui_.post([this, size, error] {
            if (!error.empty()) {
                showError(_("A downloaded file is damaged"), error + "\n\n" + _("Download the update again."));
                files_.remove();
                show("vehicles");
                return;
            }
            payload_ = size;
            usbInfo_.set_text(Glib::ustring::compose(
                _("Plug in a USB stick of at least %1. It will be completely erased and formatted (FAT32)."),
                std::to_string(minimumStickSize(size) / 1000000000ULL) + " GB"));
            refreshDrives();
        });
    });
}

void MainWindow::refreshDrives()
{
    drives_.clear();
    try {
        if (!usb_)
            usb_ = makeUsbBackend();
        drives_ = usb_->list();
    } catch (const UsbError& e) {
        usbStatus_.set_text(Glib::ustring(_("USB drives cannot be listed: ")) + e.what());
    }
    std::vector<Glib::ustring> names;
    names.reserve(drives_.size());
    for (const auto& d : drives_)
        names.emplace_back(d.description() + (d.size < withMargin(payload_) ? "  — " + Glib::ustring(_("too small")) : ""));
    driveModel_->splice(0, driveModel_->get_n_items(), names);
    if (drives_.empty()) {
        usbStatus_.set_text(_("No USB stick found. Plug one in, then refresh."));
        prepareButton_.set_sensitive(false);
    } else {
        driveDrop_.set_selected(0);
        const bool ok = drives_[0].size >= withMargin(payload_);
        prepareButton_.set_sensitive(ok);
        usbStatus_.set_text(ok ? "" : _("This USB stick is too small."));
    }
}

void MainWindow::onPrepareUsb()
{
    const auto i = driveDrop_.get_selected();
    if (i >= drives_.size())
        return;
    const UsbDrive drive = drives_[i];
    auto dialog = Gtk::AlertDialog::create(Glib::ustring::compose(_("Erase %1?"), drive.description()));
    dialog->set_detail(_("Everything on this USB stick will be lost."));
    dialog->set_buttons({_("Cancel"), _("Erase and write")});
    dialog->set_cancel_button(0);
    dialog->set_default_button(0);
    dialog->choose(*this, [this, dialog, drive](Glib::RefPtr<Gio::AsyncResult>& result) {
        try {
            if (dialog->choose_finish(result) == 1)
                startWrite(drive);
        } catch (const Glib::Error&) {
            // dismissed
        }
    });
}

// --- writing -----------------------------------------------------------------------------------

void MainWindow::buildWritePage()
{
    page(writePage_);
    writePage_.append(*heading(_("Writing the USB stick")));
    auto* note = Gtk::make_managed<Gtk::Label>(_("Do not unplug the USB stick."));
    prose(*note);
    writePage_.append(*note);
    writeStep_.set_xalign(0);
    writeStep_.set_margin_top(12);
    writeBar_.set_show_text(true);
    writeDetail_.set_xalign(0);
    writeDetail_.set_ellipsize(Pango::EllipsizeMode::START);
    writeDetail_.add_css_class("dim-label");
    writePage_.append(writeStep_);
    writePage_.append(writeBar_);
    writePage_.append(writeDetail_);
    auto* row = buttonRow();
    cancelWrite_.set_label(_("Stop"));
    cancelWrite_.signal_clicked().connect([this] {
        cancel_.cancel();
        cancelWrite_.set_sensitive(false);
    });
    row->append(cancelWrite_);
    writePage_.append(*row);
    stack_.add(writePage_, "write");
}

void MainWindow::startWrite(const UsbDrive& drive)
{
    writeStep_.set_text(_("Checking the downloaded files…"));
    writeBar_.set_fraction(0);
    writeBar_.set_text("");
    writeDetail_.set_text("");
    cancelWrite_.set_sensitive(true);
    show("write");
    const UsbWritePlan plan = files_.writePlan();
    runAsync([this, drive, plan] {
        Glib::ustring error;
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
            error = e.kind() == UsbError::Kind::NotAuthorized ? Glib::ustring(_("Permission to format the USB stick was refused."))
                                                              : Glib::ustring(e.what());
        }
        ui_.post([this, error, cancelled, corrupt] {
            if (error.empty() && !cancelled) {
                onWritten();
                return;
            }
            if (corrupt) {
                showError(_("A downloaded file is damaged"), error + "\n\n" + _("Download the update again."));
                files_.remove();
                show("vehicles");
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
    const Glib::ustring count =
        p.archiveCount > 1 ? Glib::ustring::compose(" (%1/%2)", p.archiveIndex + 1, p.archiveCount) : Glib::ustring();
    switch (p.step) {
    case UsbStep::Verifying: writeStep_.set_text(_("Checking the downloaded files…") + count); break;
    case UsbStep::Formatting:
        writeStep_.set_text(_("Formatting the USB stick…"));
        writeBar_.pulse();
        return;
    case UsbStep::CopyingLicense: writeStep_.set_text(_("Copying the license…")); return;
    case UsbStep::Extracting: writeStep_.set_text(_("Copying the update…") + count); break;
    case UsbStep::Ejecting:
        writeStep_.set_text(_("Ejecting the USB stick…"));
        writeBar_.set_fraction(1);
        return;
    case UsbStep::Done: return;
    }
    if (p.total > 0) {
        writeBar_.set_fraction(static_cast<double>(p.done) / static_cast<double>(p.total));
        writeBar_.set_text(formatSize(p.done) + " / " + formatSize(p.total));
    }
    writeDetail_.set_text(p.detail);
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
    show("done");
}

void MainWindow::buildDonePage()
{
    page(donePage_);
    donePage_.append(*heading(_("The USB stick is ready")));
    doneText_.set_text(
        _("You can unplug the USB stick. With the engine running, plug it into the vehicle and follow the "
          "instructions on the screen. The installation can take a long time: do not stop the engine."));
    prose(doneText_);
    donePage_.append(doneText_);
    auto* row = buttonRow();
    doneGuide_.set_label(_("Installation guide"));
    doneGuide_.signal_clicked().connect([this] {
        if (current_) {
            const std::string url = guideUrl(current_->guideKey, language());
            if (!url.empty())
                Gtk::UriLauncher::create(url)->launch(*this, {});
        }
    });
    doneButton_.set_label(_("Finish"));
    doneButton_.add_css_class("suggested-action");
    doneButton_.signal_clicked().connect([this] { show("vehicles"); });
    row->append(doneGuide_);
    row->append(doneButton_);
    donePage_.append(*row);
    stack_.add(donePage_, "done");
}

} // namespace openpu::gtk
