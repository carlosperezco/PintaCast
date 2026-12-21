/**
 * @file sender_window.h
 * @brief Ventana del transmisor (GTK 3).
 */
#pragma once

#include "app/app_settings.h"

#include <string>
#include <vector>

namespace gui {

/**
 * @brief Inicia GTK y el núcleo del transmisor y ejecuta la interfaz hasta que se cierra.
 * @param files Archivos recibidos como argumentos ("Abrir con…" de Windows): se añaden a la cola.
 */
int run(int& argc, char**& argv, AppResources& res, AppSettings& settings, const std::vector<std::string>& files);

} // namespace gui
