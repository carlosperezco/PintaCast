/**
 * @file main.cpp
 * @brief Punto de entrada del transmisor: recursos, ajustes, idioma y arranque.
 *
 * Opciones:
 *   --version, --help
 *   --list [--seconds N]                       Busca dispositivos y los muestra.
 *   --send <archivo|carpeta|lista.m3u|enlace> [--send ...]   Envía a la cola (sin interfaz).
 *        [--device texto] [--seconds N] [--audio ID] [--sub ID] [--seek S] [--stop]
 *        [--speed X] [--subscale X] [--subdelay S] [--sleep after|off|MIN]
 *        [--next] [--previous] [--play-index N] [--remove N] [--clear] [--save-m3u archivo]
 *        [--also texto] [--also ...]          Otros dispositivos que reproducen lo mismo (grupo).
 *   --control [--device texto] ...            Maneja la cola de otro PintaCast (con --send añade a ella).
 *   --name texto                               Nombre de este PintaCast para los demás.
 *   --verbose                                  Registro detallado.
 *   archivo1 archivo2 ...                      Abre la ventana con esos archivos en la cola.
 */
#include "app/app_settings.h"
#include "app/cli.h"
#include "version.h"

#include "vtvcore/i18n.h"
#include "vtvcore/log.h"
#include "vtvcore/net.h"

#ifndef VTV_NO_GUI
#  include "gui/sender_window.h"
#endif

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#ifdef _WIN32
#  include <windows.h>
#  include <shellapi.h>
#  include "vtvcore/util.h"
#endif

namespace {

void printHelp()
{
    std::printf("%s %s\n\n", APP_NAME, APP_VERSION);
    std::printf("  --list [--seconds N]           Look for devices and list them\n"
                "  --send FILE|URL [--send ...]   Send to the queue without a window\n"
                "       [--device TEXT]           Part of the device name, its IP or UDN\n"
                "       [--seconds N]             How long to keep running (default 20)\n"
                "       [--audio ID] [--sub ID]   Choose tracks (PintaTV; --sub -1 = off)\n"
                "       [--seek S] [--stop]       Seek to S seconds / stop at the end\n"
                "       [--speed X] [--subscale X] [--subdelay S] [--sleep after|off|MIN]  (PintaTV)\n"
                "       [--next] [--previous] [--play-index N] [--remove N] [--clear]\n"
                "       [--save-m3u FILE]         Save the queue as a playlist at the end\n"
                "       [--also TEXT]             Also play on this device, kept in sync (repeatable)\n"
                "  --control                      Control the queue of another PintaCast\n"
                "  --name TEXT                    Name other PintaCast apps see\n"
                "  --verbose                      Detailed log\n"
                "  --version, --help\n");
}

#ifdef _WIN32
void attachParentConsole()
{
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
        SetConsoleOutputCP(CP_UTF8);
    }
}
#endif

} // namespace

int main(int argc, char** argv)
{
#ifdef _WIN32
    attachParentConsole();
#endif
    // Argumentos en UTF-8. En Windows argv usa la página de códigos local y rompería
    // nombres como "Película.mkv": se leen en UTF-16 y se convierten.
    std::vector<std::string> args(argv, argv + argc);
#ifdef _WIN32
    {
        int n = 0;
        if (LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n)) {
            args.clear();
            for (int i = 0; i < n; ++i) args.push_back(vtv::util::wideToUtf8(w[i]));
            LocalFree(w);
        }
    }
#endif
    CliOptions cli;
    bool useCli = false;
    std::vector<std::string> files;   // argumentos sueltos: archivos para la cola ("Abrir con…")
    const int nargs = static_cast<int>(args.size());
    for (int i = 1; i < nargs; ++i) {
        const std::string a = args[static_cast<size_t>(i)];
        auto nextArg = [&]() -> std::string { return i + 1 < nargs ? args[static_cast<size_t>(++i)] : std::string(); };
        if (a == "--version" || a == "-v") {
            std::printf("%s %s\n", APP_NAME, APP_VERSION);
            return 0;
        }
        if (a == "--help" || a == "-h") {
            printHelp();
            return 0;
        }
        if (a == "--verbose") vtv::log::setLevel(vtv::log::Level::Debug);
        else if (a == "--list") { cli.list = true; useCli = true; }
        else if (a == "--send") { cli.send.push_back(nextArg()); useCli = true; }
        else if (a == "--device") cli.device = nextArg();
        else if (a == "--also") cli.also.push_back(nextArg());
        else if (a == "--seconds") cli.seconds = std::atoi(nextArg().c_str());
        else if (a == "--audio") cli.audio = std::atoi(nextArg().c_str());
        else if (a == "--sub") cli.subtitle = std::atoi(nextArg().c_str());
        else if (a == "--seek") cli.seek = std::atof(nextArg().c_str());
        else if (a == "--stop") cli.stopAtEnd = true;
        else if (a == "--speed") cli.speed = std::atof(nextArg().c_str());
        else if (a == "--subscale") cli.subScale = std::atof(nextArg().c_str());
        else if (a == "--subdelay") cli.subDelay = std::atof(nextArg().c_str());
        else if (a == "--sleep") { cli.sleep = nextArg(); useCli = true; }
        else if (a == "--control") { cli.control = true; useCli = true; }
        else if (a == "--next" || a == "--previous" || a == "--clear" || a == "--pause" || a == "--play")
            { cli.actions.push_back(a.substr(2)); useCli = true; }
        else if (a == "--play-index" || a == "--remove") { cli.actions.push_back(a.substr(2) + ":" + nextArg()); useCli = true; }
        else if (a == "--wait") cli.actions.push_back("wait:" + nextArg());
        else if (a == "--save-m3u") cli.saveM3u = nextArg();
        else if (a == "--name") cli.name = nextArg();
        else if (!a.empty() && a[0] != '-') files.push_back(a);
    }

    if (!vtv::net::init()) {
        std::fprintf(stderr, "No se pudo iniciar la red\n");
        return 1;
    }
    AppResources res;
    if (!res.locate(APP_ID)) vtv::log::warn("app", "No se encontraron los recursos (lang/, config/)");
    AppSettings settings;
    settings.load(vtv::paths::userConfigDir(APP_ORGANIZATION, APP_NAME), res);
    const std::string lang = settings.effectiveLanguage();
    if (!vtv::i18n::global().load(res.langFile(lang), lang)) vtv::i18n::global().load(res.langFile("en"), "en");
    cli.port = settings.port;

    int rc = 0;
#ifndef VTV_NO_GUI
    rc = useCli ? runCli(cli) : gui::run(argc, argv, res, settings, files);
#else
    if (!useCli) {
        printHelp();
        rc = 1;
    } else {
        rc = runCli(cli);
    }
#endif
    vtv::net::cleanup();
    return rc;
}
