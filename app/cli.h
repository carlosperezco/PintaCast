/**
 * @file cli.h
 * @brief Modo línea de órdenes del transmisor (pruebas y uso sin interfaz).
 */
#pragma once

#include <string>
#include <vector>

struct CliOptions {
    bool list = false;              ///< --list: buscar y mostrar dispositivos.
    int seconds = 0;                ///< --seconds N: duración (0 = valor por defecto).
    std::vector<std::string> send;  ///< --send X (varias veces): archivos o enlaces para la cola.
    std::string device;             ///< --device texto: parte del nombre, IP o UDN.
    int audio = -1;                 ///< --audio ID: pista de audio a elegir (PintaTV).
    int subtitle = -2;              ///< --sub ID: subtítulo a elegir (-1 = desactivar).
    double seek = -1;               ///< --seek S: buscar a S segundos.
    bool stopAtEnd = false;         ///< --stop: detener al terminar.
    double speed = 0;               ///< --speed X (PintaTV).
    double subScale = 0;            ///< --subscale X (PintaTV).
    double subDelay = 1e9;          ///< --subdelay S (PintaTV; 1e9 = no cambiar).
    std::string sleep;              ///< --sleep after|off|<minutos>.
    bool control = false;           ///< --control: no envía; sigue la cola de otro PintaCast.
    std::vector<std::string> actions; ///< --next, --previous, --play-index N, --remove N, --clear (en orden).
    std::string saveM3u;            ///< --save-m3u archivo: guarda la cola al terminar.
    std::string name;               ///< --name: nombre de este PintaCast para los demás.
    std::vector<std::string> also;  ///< --also texto: otros dispositivos que reproducen lo mismo (grupo).
    int port = 39530;
};

/// Ejecuta el modo línea de órdenes. Devuelve el código de salida.
int runCli(const CliOptions& opt);
