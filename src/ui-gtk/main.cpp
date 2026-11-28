// SPDX-License-Identifier: MIT
#include "main_window.hpp"

#include "openpu/storage.hpp"

#include <clocale>
#include <cstdlib>
#include <glibmm/i18n.h>
#include <gtkmm/application.h>

int main(int argc, char* argv[])
{
    // A language chosen in the settings overrides the session language (gettext reads LANGUAGE).
    try {
        const auto settings = openpu::Settings::load(openpu::paths::configDir() / "config.json");
        if (!settings.language.empty())
            (void)setenv("LANGUAGE", settings.language.c_str(), 1); // NOLINT(concurrency-mt-unsafe): no thread yet
    } catch (const openpu::StorageError&) {
        // dismissed: the window reports unreadable settings itself
    }
    (void)std::setlocale(LC_ALL, ""); // NOLINT(concurrency-mt-unsafe): no thread yet
    // OPENPU_LOCALEDIR lets a build-tree binary find its translations.
    const char* localeDir = std::getenv("OPENPU_LOCALEDIR"); // NOLINT(concurrency-mt-unsafe)
    bindtextdomain(GETTEXT_PACKAGE, localeDir != nullptr ? localeDir : OPENPU_LOCALEDIR);
    bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
    textdomain(GETTEXT_PACKAGE);

    auto app = Gtk::Application::create("io.github.openpu.OpenPU");
    return app->make_window_and_run<openpu::gtk::MainWindow>(argc, argv);
}
