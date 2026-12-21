/**
 * @file app_settings.h
 * @brief Recursos de la aplicación y ajustes del usuario del transmisor.
 */
#pragma once

#include "vtvcore/settings.h"

#include <filesystem>
#include <string>

/// Recursos (config/app.conf, lang/, assets/).
struct AppResources {
    std::filesystem::path dir;
    vtv::KeyValueFile appConf;

    bool locate(const std::string& appId);
    std::filesystem::path langFile(const std::string& language) const { return dir / "lang" / (language + ".lang"); }
};

/// Ajustes del usuario (settings.conf).
struct AppSettings {
    std::string language;     ///< "es", "en", "it" o vacío (idioma del sistema).
    std::string lastDevice;   ///< UDN del último dispositivo elegido (se vuelve a elegir al aparecer).
    std::string lastFolder;   ///< Última carpeta usada al añadir archivos.
    int port = 39530;

    std::filesystem::path file;

    void load(const std::filesystem::path& configDir, const AppResources& res);
    bool save() const;
    std::string effectiveLanguage() const;
};
