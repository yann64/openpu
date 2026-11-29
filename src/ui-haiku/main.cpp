// SPDX-License-Identifier: MIT
#include "main_window.hpp"

#include "openpu/storage.hpp"

#include <Application.h>
#include <LocaleRoster.h>
#include <Message.h>
#include <Path.h>
#include <PathFinder.h>

#include "i18n.hpp"

#include <cctype>
#include <clocale>
#include <cstdlib>
#include <string>

namespace {

constexpr const char* kSignature = "application/x-vnd.openpu-OpenPU";

/// First preferred language of the Locale preferences ("fr", "en_US"...), empty if unknown.
std::string preferredLanguage()
{
    BMessage languages;
    if (BLocaleRoster::Default()->GetPreferredLanguages(&languages) != B_OK)
        return {};
    const char* language = nullptr;
    if (languages.FindString("language", 0, &language) != B_OK || language == nullptr)
        return {};
    return language;
}

/// Translations directory: OPENPU_LOCALEDIR (build tree), else data/locale of the installation
/// location holding the application (system or user packages), else the configured one.
std::string localeDir()
{
    if (const char* dir = std::getenv("OPENPU_LOCALEDIR")) // NOLINT(concurrency-mt-unsafe): no thread yet
        return dir;
    BPath path;
    if (BPathFinder().FindPath(B_FIND_PATH_DATA_DIRECTORY, "locale", B_FIND_PATH_EXISTING_ONLY, path) == B_OK)
        return path.Path();
    return OPENPU_LOCALEDIR;
}

class App : public BApplication {
public:
    explicit App(std::string language) : BApplication(kSignature), language_(std::move(language)) {}

    void ReadyToRun() override { (new openpu::haiku::MainWindow(language_))->Show(); }

private:
    std::string language_;
};

} // namespace

int main()
{
    // A language chosen in the settings overrides the one of the Locale preferences.
    std::string language;
    try {
        language = openpu::Settings::load(openpu::paths::configDir() / "config.json").language;
    } catch (const openpu::StorageError&) {
        // dismissed: the window reports unreadable settings itself
    }
    if (language.empty())
        language = preferredLanguage();
    if (language.empty())
        language = "en";

    // gettext follows LANGUAGE, but only when the message locale is not "C".
    (void)setenv("LANGUAGE", language.c_str(), 1); // NOLINT(concurrency-mt-unsafe): no thread yet
    (void)setenv("LC_MESSAGES", "en_US.UTF-8", 0); // NOLINT(concurrency-mt-unsafe)
    (void)std::setlocale(LC_ALL, "");              // NOLINT(concurrency-mt-unsafe)
    bindtextdomain(GETTEXT_PACKAGE, localeDir().c_str());
    bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
    textdomain(GETTEXT_PACKAGE);

    std::string twoLetters;
    for (char c : language.substr(0, 2))
        twoLetters.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));

    App app(twoLetters);
    app.Run();
    return 0;
}
