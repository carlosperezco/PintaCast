/**
 * @file app_settings.cpp
 * @brief Recursos y ajustes del transmisor.
 */
#include "app/app_settings.h"
#include "version.h"

#include "vtvcore/i18n.h"
#include "vtvcore/log.h"
#include "vtvcore/util.h"

#include <system_error>

bool AppResources::locate(const std::string& appId)
{
    const auto exe = vtv::paths::executableDir();
    const std::filesystem::path candidates[] = {exe, exe.parent_path() / "share" / appId, std::filesystem::current_path()};
    for (const auto& c : candidates) {
        std::error_code ec;
        if (std::filesystem::exists(c / "lang" / "en.lang", ec)) {
            dir = c;
            appConf.load(dir / "config" / "app.conf");
            return true;
        }
    }
    dir = exe;
    return false;
}

void AppSettings::load(const std::filesystem::path& configDir, const AppResources& res)
{
    file = configDir / "settings.conf";
    vtv::KeyValueFile kv;
    kv.load(file);
    language = kv.get("language");
    if (language != "es" && language != "en" && language != "it") language.clear();
    lastDevice = kv.get("last_device");
    lastFolder = kv.get("last_folder");
    port = static_cast<int>(kv.getInt("port", res.appConf.getInt("default_port", 39530)));
    if (port < 1024 || port > 65000) port = 39530;
}

bool AppSettings::save() const
{
    vtv::KeyValueFile kv;
    kv.set("language", language);
    kv.set("last_device", lastDevice);
    kv.set("last_folder", lastFolder);
    kv.setInt("port", port);
    const bool ok = kv.save(file, std::string(APP_NAME) + " — ajustes del usuario (se pueden editar con la aplicación cerrada)");
    if (!ok) vtv::log::warn("app", "No se pudieron guardar los ajustes en " + vtv::util::pathToUtf8(file));
    return ok;
}

std::string AppSettings::effectiveLanguage() const
{
    return language.empty() ? vtv::i18n::systemLanguage() : language;
}
