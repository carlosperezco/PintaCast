/**
 * @file cli.cpp
 * @brief Modo línea de órdenes: --list, --send y --control (sirve también para las pruebas).
 */
#include "app/cli.h"

#include "vtvcore/i18n.h"
#include "vtvcore/sender.h"
#include "vtvcore/util.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <thread>

using vtv::sender::DeviceInfo;
using vtv::sender::QueueInfo;
using vtv::sender::QueueItem;
using vtv::sender::Sender;
using vtv::sender::Status;

namespace {

bool matches(const DeviceInfo& d, const std::string& filter)
{
    if (filter.empty()) return true;
    const std::string f = vtv::util::toLower(filter);
    return vtv::util::toLower(d.name).find(f) != std::string::npos || d.address == filter || d.id == filter;
}

bool isPlaylist(const std::string& path)
{
    const std::string l = vtv::util::toLower(path);
    return (l.size() > 4 && l.compare(l.size() - 4, 4, ".m3u") == 0) ||
           (l.size() > 5 && l.compare(l.size() - 5, 5, ".m3u8") == 0);
}

/// Archivo, carpeta, lista .m3u o enlace → elementos de la cola.
std::vector<QueueItem> itemsFor(const std::string& s)
{
    namespace fs = std::filesystem;
    if (!vtv::util::urlScheme(s).empty() && s.find("://") != std::string::npos) return {QueueItem::fromUrl(s)};
    const fs::path p = vtv::util::u8path(s);
    std::error_code ec;
    if (fs::is_directory(p, ec)) {
        auto v = QueueItem::fromFolder(p);
        std::printf("Carpeta: %s (%zu elementos)\n", s.c_str(), v.size());
        return v;
    }
    if (isPlaylist(s)) {
        std::string text;
        if (!vtv::util::readFile(p, text)) {
            std::fprintf(stderr, "No se puede leer %s\n", s.c_str());
            return {};
        }
        auto v = vtv::sender::parseM3u(text, p.parent_path());
        std::printf("Lista: %s (%zu elementos)\n", s.c_str(), v.size());
        return v;
    }
    QueueItem it = QueueItem::fromPath(p);
    std::printf("Archivo: %s (%zu subtítulos)\n", it.file.name.c_str(), it.subtitles.size());
    return {std::move(it)};
}

} // namespace

int runCli(const CliOptions& opt)
{
    std::mutex m;
    std::condition_variable cv;
    std::vector<DeviceInfo> devices;
    Status last;
    std::vector<QueueItem> lastQueue;
    QueueInfo lastInfo;
    std::string lastQueueLine;
    bool everPlayed = false;

    Sender sender;
    if (!opt.name.empty()) sender.setName(opt.name);
    sender.setCallbacks(
        [&](const std::vector<DeviceInfo>& d) {
            std::lock_guard<std::mutex> lock(m);
            devices = d;
            cv.notify_all();
        },
        [&](const Status& s) {
            std::lock_guard<std::mutex> lock(m);
            if (s.state != last.state || s.current != last.current || s.tracks.size() != last.tracks.size() ||
                s.speed != last.speed || s.subtitleScale != last.subtitleScale || s.subtitleDelay != last.subtitleDelay ||
                s.sleep != last.sleep || !s.error.empty()) {
                std::string tracks;
                for (const auto& t : s.tracks)
                    tracks += std::string(" ") + (t.type == vtv::TrackInfo::Type::Audio ? "A" : "S") +
                              std::to_string(t.id) + (t.selected ? "*" : "");
                const char* sleepName = s.sleep == vtv::sender::Sleep::AfterCurrent ? "al terminar"
                                        : s.sleep == vtv::sender::Sleep::Timer   ? "temporizador"
                                                                                 : "no";
                std::printf("[estado] %s  elemento=%d  %s/%s  vel=%s sub=%s/%s apagado=%s%s%s\n",
                            s.state.empty() ? "-" : s.state.c_str(), s.current + 1,
                            vtv::util::formatTime(s.position).c_str(), vtv::util::formatTime(s.duration).c_str(),
                            vtv::util::formatDouble(s.speed, 2).c_str(), vtv::util::formatDouble(s.subtitleScale, 2).c_str(),
                            vtv::util::formatDouble(s.subtitleDelay, 2).c_str(), sleepName,
                            tracks.empty() ? "" : ("  pistas:" + tracks).c_str(),
                            s.error.empty() ? "" : ("  " + vtv::i18n::tr(s.error) + " " + s.errorDetail).c_str());
                std::fflush(stdout);
            }
            // Grupo: desfase de cada dispositivo (como mucho una línea cada 2 s).
            static uint64_t lastGroupLine = 0;
            if (!s.group.empty() && vtv::util::nowMs() - lastGroupLine >= 2000) {
                lastGroupLine = vtv::util::nowMs();
                std::string line = "[grupo]";
                for (const auto& g : s.group) {
                    line += " " + g.name + "=" + (g.state.empty() ? "-" : g.state);
                    if (g.offsetKnown) {
                        const std::string v = vtv::util::formatDouble(g.offset, 2);
                        line += std::string(v[0] == '-' ? " " : " +") + v + "s" + (g.synced ? " ok" : "");
                    }
                    line += g.pintaTV ? " [PintaTV];" : ";";
                }
                std::printf("%s\n", line.c_str());
                std::fflush(stdout);
            }
            if (s.state == "PLAYING") everPlayed = true;
            last = s;
            cv.notify_all();
        },
        [&](const std::vector<QueueItem>& q, int current, const QueueInfo& info) {
            std::lock_guard<std::mutex> lock(m);
            std::string line = info.remote ? "[cola de " + info.ownerName + "]" : std::string("[cola]");
            for (size_t i = 0; i < q.size(); ++i)
                line += std::string(" ") + (static_cast<int>(i) == current ? ">" : "") + q[i].title +
                        (q[i].subtitleCount() ? "(+" + std::to_string(q[i].subtitleCount()) + ")" : "");
            if (line != lastQueueLine) {
                std::printf("%s\n", line.c_str());
                std::fflush(stdout);
                lastQueueLine = line;
            }
            lastQueue = q;
            lastInfo = info;
            cv.notify_all();
        });
    if (!sender.start(static_cast<uint16_t>(opt.port))) {
        std::fprintf(stderr, "%s\n", vtv::i18n::tr("error.port").c_str());
        return 1;
    }

    // Esperar a los dispositivos
    const int searchSecs = opt.list ? (opt.seconds > 0 ? opt.seconds : 4) : 8;
    DeviceInfo chosen;
    {
        std::unique_lock<std::mutex> lock(m);
        cv.wait_for(lock, std::chrono::seconds(searchSecs), [&] {
            if (opt.list) return false;
            for (const auto& d : devices)
                if (matches(d, opt.device)) {
                    chosen = d;
                    return true;
                }
            return false;
        });
        if (opt.list) {
            for (const auto& d : devices)
                std::printf("%-32s %-15s %s%s\n", d.name.c_str(), d.address.c_str(), d.model.c_str(),
                            d.pintaTV ? "  [PintaTV]" : "");
            if (devices.empty()) std::printf("(ninguno)\n");
            sender.stop();
            return 0;
        }
    }
    if (chosen.id.empty()) {
        std::fprintf(stderr, "No se encontró ningún dispositivo%s\n",
                     opt.device.empty() ? "" : (" que coincida con '" + opt.device + "'").c_str());
        sender.stop();
        return 2;
    }
    std::printf("Dispositivo: %s (%s)%s\n", chosen.name.c_str(), chosen.address.c_str(), chosen.pintaTV ? " [PintaTV]" : "");
    sender.selectDevice(chosen.id);
    if (!opt.also.empty()) {
        // Grupo: se espera un poco a que aparezcan todos.
        std::vector<std::string> ids;
        std::unique_lock<std::mutex> lock(m);
        cv.wait_for(lock, std::chrono::seconds(4), [&] {
            ids.clear();
            for (const auto& f : opt.also)
                for (const auto& d : devices)
                    if (d.id != chosen.id && matches(d, f) &&
                        std::find(ids.begin(), ids.end(), d.id) == ids.end()) {
                        ids.push_back(d.id);
                        break;
                    }
            return ids.size() >= opt.also.size();
        });
        for (const auto& id : ids)
            for (const auto& d : devices)
                if (d.id == id) std::printf("También en: %s (%s)%s\n", d.name.c_str(), d.address.c_str(), d.pintaTV ? " [PintaTV]" : "");
        if (ids.size() < opt.also.size()) std::printf("Aviso: no se encontraron todos los dispositivos de --also\n");
        lock.unlock();
        sender.setGroup(ids);
    }

    std::vector<QueueItem> items;
    for (const auto& s : opt.send)
        for (auto& it : itemsFor(s)) items.push_back(std::move(it));

    if (opt.control) {
        // Modo «controlar»: esperar a ver la cola de otro PintaCast.
        std::unique_lock<std::mutex> lock(m);
        if (!cv.wait_for(lock, std::chrono::seconds(8), [&] { return lastInfo.remote; }))
            std::printf("[control] El TV no anuncia ninguna cola de otro PintaCast\n");
    } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(500)); // primer estado / canal PintaTV
    }
    if (!items.empty()) sender.addToQueue(std::move(items), !opt.control);

    const int total = opt.seconds > 0 ? opt.seconds : 20;
    bool actionsDone = false;
    for (int t = 0; t < total * 2; ++t) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        if (!actionsDone && t >= (opt.control ? 2 : 8)) {
            actionsDone = true;
            if (opt.audio >= 0) sender.selectTrack(vtv::TrackInfo::Type::Audio, opt.audio);
            if (opt.subtitle >= -1) sender.selectTrack(vtv::TrackInfo::Type::Subtitle, opt.subtitle);
            if (opt.seek >= 0) sender.seek(opt.seek);
            if (opt.speed > 0) sender.setSpeed(opt.speed);
            if (opt.subScale > 0) sender.setSubtitleScale(opt.subScale);
            if (opt.subDelay < 1e8) sender.setSubtitleDelay(opt.subDelay);
            if (opt.sleep == "after") sender.setSleep(vtv::sender::Sleep::AfterCurrent);
            else if (opt.sleep == "off") sender.setSleep(vtv::sender::Sleep::Off);
            else if (!opt.sleep.empty()) sender.setSleep(vtv::sender::Sleep::Timer, std::atoi(opt.sleep.c_str()));
            for (const auto& a : opt.actions) {
                std::printf("[acción] %s\n", a.c_str());
                if (a == "next") sender.next();
                else if (a == "previous") sender.previous();
                else if (a == "clear") sender.clearQueue();
                else if (a == "pause") sender.pause();
                else if (a == "play") sender.play();
                else if (a == "stop") sender.stopPlayback();
                else if (vtv::util::startsWith(a, "play-index:")) sender.playIndex(std::atoi(a.c_str() + 11) - 1);
                else if (vtv::util::startsWith(a, "remove:")) sender.removeFromQueue(std::atoi(a.c_str() + 7) - 1);
                else if (vtv::util::startsWith(a, "wait:")) std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(a.c_str() + 5)));
            }
        }
        std::lock_guard<std::mutex> lock(m);
        if (!opt.control && everPlayed && last.current < 0 && (last.state == "STOPPED" || last.state == "NO_MEDIA_PRESENT"))
            break;
    }
    {
        std::lock_guard<std::mutex> lock(m);
        std::printf("[fin] %s posición %s\n", last.state.c_str(), vtv::util::formatTime(last.position).c_str());
        if (!opt.saveM3u.empty()) {
            const std::string text = vtv::sender::toM3u(lastQueue);
            if (vtv::util::writeFileAtomic(vtv::util::u8path(opt.saveM3u), text)) std::printf("Lista guardada: %s\n", opt.saveM3u.c_str());
            else std::fprintf(stderr, "No se pudo guardar %s\n", opt.saveM3u.c_str());
        }
    }
    if (opt.stopAtEnd) {
        sender.stopPlayback();
        std::this_thread::sleep_for(std::chrono::milliseconds(800));
    }
    sender.stop();
    return 0;
}
