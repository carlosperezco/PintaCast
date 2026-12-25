/**
 * @file sender_window.cpp
 * @brief Ventana del transmisor.
 *
 *   ┌ Menú ───────────────────────────────────────────────────────────────┐
 *   │ Dispositivos [↻] │ Cola de reproducción  [+archivos][+carpeta][+enlace][▲][▼][✕][vaciar]
 *   │  TV salón        │  ▶ 1  Película.mkv          · 2 subtítulos
 *   │  PintaTV (PC)    │    2  Capítulo 2.mkv
 *   │                  ├──────────────────────────────────────────────────┤
 *   │                  │ Título — Reproduciendo                              │
 *   │                  │ 0:12:03 ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━ 1:45:10   │
 *   │                  │ [⏮][⏯][⏹][⏭]                   🔊 ━━━━━━━━         │
 *   │                  │ Audio [Español · AC3 ▾]  Subtítulos [Desactivados ▾]│
 *   │                  │ Tamaño [A−] 100 % [A+]  Retraso [−] 0.0 [+]          │
 *   │                  │ Velocidad [1× ▾]   Apagado [Desactivado ▾]           │
 *   └ Barra de estado ────────────────────────────────────────────────────┘
 *
 * Si el TV reproduce la cola de otro PintaCast, la lista muestra esa cola ("Cola de …") y
 * todas las acciones (añadir, quitar, mover, elegir) se hacen sobre ella.
 *
 * El núcleo (vtv::sender::Sender) avisa en su hilo; aquí se pasa todo al hilo de GTK
 * con g_idle_add. La interfaz nunca bloquea: las órdenes solo se encolan.
 */
#include "gui/sender_window.h"
#include "version.h"

#include "vtvcore/i18n.h"
#include "vtvcore/log.h"
#include "vtvcore/sender.h"
#include "vtvcore/util.h"

#include <gtk/gtk.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace gui {

using vtv::i18n::tr;
using vtv::sender::DeviceInfo;
using vtv::sender::QueueInfo;
using vtv::sender::QueueItem;
using vtv::sender::Sender;
using vtv::sender::Status;

namespace {

/// Ejecuta una función en el hilo de GTK.
void runOnUi(std::function<void()> fn)
{
    auto* heap = new std::function<void()>(std::move(fn));
    g_idle_add(
        [](gpointer data) -> gboolean {
            std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()>*>(data));
            (*f)();
            return G_SOURCE_REMOVE;
        },
        heap);
}

/// Texto traducido con un valor: "{n}" se sustituye por @p value.
std::string trf(const std::string& key, const std::string& value)
{
    std::string t = tr(key);
    const size_t p = t.find("{n}");
    if (p != std::string::npos) t.replace(p, 3, value);
    return t;
}

bool hasExtension(const std::string& name, std::initializer_list<const char*> exts)
{
    const std::string l = vtv::util::toLower(name);
    for (const char* e : exts) {
        const std::string x = std::string(".") + e;
        if (l.size() > x.size() && l.compare(l.size() - x.size(), x.size(), x) == 0) return true;
    }
    return false;
}

GtkWidget* iconButton(const char* icon, const std::string& tooltip)
{
    GtkWidget* b = gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(b, tooltip.c_str());
    return b;
}

enum QueueColumns { COL_MARK, COL_INDEX, COL_TITLE, COL_DETAIL, COL_COUNT };

const char* const kCss = R"css(
.now-title { font-size: 16px; font-weight: bold; }
.dim { color: alpha(currentColor, 0.65); }
.badge { font-size: 11px; color: #1e7a5a; }
)css";

class SenderWindow {
public:
    SenderWindow(Sender& sender, AppResources& res, AppSettings& settings)
        : sender_(sender), res_(res), settings_(settings)
    {
    }

    ~SenderWindow()
    {
        if (seekTimer_) g_source_remove(seekTimer_);
    }

    void build();
    /// Añade archivos (rutas UTF-8) a la cola.
    void addPaths(const std::vector<std::string>& utf8Paths);
    void destroy()
    {
        if (window_) gtk_widget_destroy(window_);
        window_ = nullptr;
    }

    // Avisos del núcleo (hilo de GTK)
    void onDevices(std::vector<DeviceInfo> list);
    void onStatus(Status s);
    void onQueue(std::vector<QueueItem> q, int current, QueueInfo info);

private:
    // Construcción
    GtkWidget* buildMenu();
    GtkWidget* buildDevices();
    GtkWidget* buildQueue();
    GtkWidget* buildPlayer();

    // Acciones
    void addFiles();
    void addFolder();
    void addUrl();
    void openList();
    void saveList();
    void updateSettings(const Status& s);
    int selectedQueueRow() const;
    void showAbout();
    /// Guarda el idioma elegido ("" = el del sistema); se aplica al reiniciar.
    void setLanguage(const std::string& lang);
    void showError(const std::string& msg);
    void updateTracks(const Status& s);
    void setStatusText(const std::string& text);
    /// Casillas «También»: activas según el grupo; la del dispositivo elegido, desactivada.
    void refreshAlsoChecks();
    void updateGroup(const Status& s);

    // Señales (funciones estáticas: GTK es C)
    static void onDeviceSelected(GtkListBox*, GtkListBoxRow* row, gpointer self);
    static void onAlsoToggled(GtkToggleButton* b, gpointer self);
    static void onRowActivated(GtkTreeView*, GtkTreePath* path, GtkTreeViewColumn*, gpointer self);
    static gboolean onSeekChange(GtkRange*, GtkScrollType, gdouble value, gpointer self);
    static void onVolumeChanged(GtkRange* r, gpointer self);
    static void onAudioChanged(GtkComboBox* c, gpointer self);
    static void onSubsChanged(GtkComboBox* c, gpointer self);
    static void onDragData(GtkWidget*, GdkDragContext* ctx, gint, gint, GtkSelectionData* data, guint, guint time,
                           gpointer self);
    static gboolean onKey(GtkWidget*, GdkEventKey* ev, gpointer self);
    static void onSpeedChanged(GtkComboBox* c, gpointer self);
    static void onSleepChanged(GtkComboBox* c, gpointer self);

    Sender& sender_;
    AppResources& res_;
    AppSettings& settings_;

    GtkWidget* window_ = nullptr;
    GtkWidget* deviceList_ = nullptr;
    GtkWidget* deviceHint_ = nullptr;
    GtkWidget* groupLabel_ = nullptr;
    GtkListStore* queueStore_ = nullptr;
    GtkWidget* queueView_ = nullptr;
    GtkWidget* queueHint_ = nullptr;
    GtkWidget* nowTitle_ = nullptr;
    GtkWidget* nowState_ = nullptr;
    GtkWidget* seek_ = nullptr;
    GtkWidget* posLabel_ = nullptr;
    GtkWidget* durLabel_ = nullptr;
    GtkWidget* playButton_ = nullptr;
    GtkWidget* playIcon_ = nullptr;
    GtkWidget* volume_ = nullptr;
    GtkWidget* muteButton_ = nullptr;
    GtkWidget* audioCombo_ = nullptr;
    GtkWidget* subsCombo_ = nullptr;
    GtkWidget* tracksBox_ = nullptr;
    GtkWidget* subSizeBox_ = nullptr;
    GtkWidget* subSizeLabel_ = nullptr;
    GtkWidget* subDelayBox_ = nullptr;
    GtkWidget* subDelayLabel_ = nullptr;
    GtkWidget* speedBox_ = nullptr;
    GtkWidget* speedCombo_ = nullptr;
    GtkWidget* sleepCombo_ = nullptr;
    GtkWidget* settingsBox_ = nullptr;
    GtkWidget* queueTitle_ = nullptr;
    GtkWidget* saveListItem_ = nullptr;
    GtkWidget* statusBar_ = nullptr;

    std::vector<DeviceInfo> devices_;
    std::string selectedId_;
    std::set<std::string> groupIds_;   ///< Otros dispositivos que reproducen lo mismo (no se guarda).
    std::vector<QueueItem> queue_;
    int current_ = -1;
    QueueInfo queueInfo_;
    Status status_;
    std::string tracksKey_;
    bool updating_ = false;       ///< Cambios hechos por el programa: no se reenvían al núcleo.
    bool userPicked_ = false;     ///< El usuario ya eligió un dispositivo en esta sesión.
    guint seekTimer_ = 0;
    double pendingSeek_ = -1;
    bool autoPlayPending_ = false; ///< Reproducir la cola en cuanto se elija un dispositivo.
};

// =============================================================================
// Construcción
// =============================================================================
void SenderWindow::build()
{
    GtkCssProvider* css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, kCss, -1, nullptr);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    GList* icons = nullptr;
    for (int size : {16, 32, 48, 64, 128, 256}) {
        const auto f = res_.dir / "assets" / ("icon-" + std::to_string(size) + ".png");
        if (GdkPixbuf* pb = gdk_pixbuf_new_from_file(vtv::util::pathToUtf8(f).c_str(), nullptr)) icons = g_list_append(icons, pb);
    }
    if (icons) {
        gtk_window_set_default_icon_list(icons);
        g_list_free_full(icons, g_object_unref);
    }

    window_ = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window_), res_.appConf.get("title", APP_NAME).c_str());
    gtk_window_set_default_size(GTK_WINDOW(window_), 1020, 640);
    g_signal_connect(window_, "delete-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
                         gtk_main_quit();
                         return TRUE;
                     }),
                     nullptr);
    g_signal_connect(window_, "key-press-event", G_CALLBACK(&SenderWindow::onKey), this);

    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(window_), vbox);
    gtk_box_pack_start(GTK_BOX(vbox), buildMenu(), FALSE, FALSE, 0);

    GtkWidget* paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_box_pack_start(GTK_BOX(vbox), paned, TRUE, TRUE, 0);
    gtk_paned_pack1(GTK_PANED(paned), buildDevices(), FALSE, FALSE);
    GtkWidget* right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(right), buildQueue(), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(right), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), buildPlayer(), FALSE, FALSE, 0);
    gtk_paned_pack2(GTK_PANED(paned), right, TRUE, FALSE);
    gtk_paned_set_position(GTK_PANED(paned), 270);

    statusBar_ = gtk_label_new("");
    gtk_widget_set_halign(statusBar_, GTK_ALIGN_START);
    gtk_widget_set_margin_start(statusBar_, 10);
    gtk_widget_set_margin_top(statusBar_, 4);
    gtk_widget_set_margin_bottom(statusBar_, 4);
    gtk_label_set_ellipsize(GTK_LABEL(statusBar_), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), statusBar_, FALSE, FALSE, 0);

    gtk_widget_show_all(window_);
    gtk_widget_hide(tracksBox_);
    gtk_widget_hide(subSizeBox_);
    gtk_widget_hide(subDelayBox_);
    gtk_widget_hide(speedBox_);
    onStatus(Status());
    setStatusText(tr("state.select_device"));
}

GtkWidget* SenderWindow::buildMenu()
{
    GtkWidget* bar = gtk_menu_bar_new();
    auto menu = [bar](const std::string& title) {
        GtkWidget* item = gtk_menu_item_new_with_mnemonic(title.c_str());
        GtkWidget* m = gtk_menu_new();
        gtk_menu_item_set_submenu(GTK_MENU_ITEM(item), m);
        gtk_menu_shell_append(GTK_MENU_SHELL(bar), item);
        return m;
    };
    auto item = [this](GtkWidget* m, const std::string& text, GCallback cb) {
        GtkWidget* i = gtk_menu_item_new_with_mnemonic(text.c_str());
        g_signal_connect_swapped(i, "activate", cb, this);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), i);
        return i;
    };
    GtkWidget* file = menu(tr("menu.file"));
    item(file, tr("menu.add_files"), G_CALLBACK(+[](SenderWindow* w) { w->addFiles(); }));
    item(file, tr("menu.add_folder"), G_CALLBACK(+[](SenderWindow* w) { w->addFolder(); }));
    item(file, tr("menu.add_url"), G_CALLBACK(+[](SenderWindow* w) { w->addUrl(); }));
    gtk_menu_shell_append(GTK_MENU_SHELL(file), gtk_separator_menu_item_new());
    item(file, tr("menu.open_list"), G_CALLBACK(+[](SenderWindow* w) { w->openList(); }));
    saveListItem_ = item(file, tr("menu.save_list"), G_CALLBACK(+[](SenderWindow* w) { w->saveList(); }));
    gtk_menu_shell_append(GTK_MENU_SHELL(file), gtk_separator_menu_item_new());
    item(file, tr("menu.quit"), G_CALLBACK(+[](SenderWindow*) { gtk_main_quit(); }));
    // Idioma: se guarda en los ajustes y se aplica al reiniciar (como en PintaTV).
    GtkWidget* langMenu = menu(tr("menu.language"));
    GSList* group = nullptr;
    static const char* const kLangs[][2] = {{"", nullptr}, {"en", "English"}, {"es", "Español"}, {"it", "Italiano"}};
    for (const auto& l : kLangs) {
        const std::string label = l[1] ? l[1] : tr("language.system");
        GtkWidget* r = gtk_radio_menu_item_new_with_label(group, label.c_str());
        group = gtk_radio_menu_item_get_group(GTK_RADIO_MENU_ITEM(r));
        gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(r), settings_.language == l[0]);
        g_object_set_data_full(G_OBJECT(r), "lang", g_strdup(l[0]), g_free);
        g_signal_connect(r, "toggled", G_CALLBACK(+[](GtkCheckMenuItem* mi, SenderWindow* w) {
                             if (!gtk_check_menu_item_get_active(mi)) return;
                             w->setLanguage(static_cast<const char*>(g_object_get_data(G_OBJECT(mi), "lang")));
                         }),
                         this);
        gtk_menu_shell_append(GTK_MENU_SHELL(langMenu), r);
    }
    GtkWidget* help = menu(tr("menu.help"));
    item(help, tr("menu.about"), G_CALLBACK(+[](SenderWindow* w) { w->showAbout(); }));
    return bar;
}

GtkWidget* SenderWindow::buildDevices()
{
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    gtk_widget_set_size_request(box, 220, -1);

    GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* title = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(title), ("<b>" + tr("devices.title") + "</b>").c_str());
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(head), title, TRUE, TRUE, 0);
    GtkWidget* refresh = iconButton("view-refresh-symbolic", tr("devices.refresh"));
    g_signal_connect_swapped(refresh, "clicked", G_CALLBACK(+[](SenderWindow* w) { w->sender_.refresh(); }), this);
    gtk_box_pack_start(GTK_BOX(head), refresh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), head, FALSE, FALSE, 0);

    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    deviceList_ = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(deviceList_), GTK_SELECTION_SINGLE);
    g_signal_connect(deviceList_, "row-selected", G_CALLBACK(&SenderWindow::onDeviceSelected), this);
    gtk_container_add(GTK_CONTAINER(scroll), deviceList_);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);

    deviceHint_ = gtk_label_new(tr("devices.searching").c_str());
    gtk_label_set_line_wrap(GTK_LABEL(deviceHint_), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(deviceHint_), "dim");
    gtk_box_pack_start(GTK_BOX(box), deviceHint_, FALSE, FALSE, 0);

    // Grupo: desfase de cada dispositivo marcado con «También».
    groupLabel_ = gtk_label_new(nullptr);
    gtk_label_set_line_wrap(GTK_LABEL(groupLabel_), TRUE);
    gtk_label_set_xalign(GTK_LABEL(groupLabel_), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(groupLabel_), "dim");
    gtk_widget_set_no_show_all(groupLabel_, TRUE);
    gtk_box_pack_start(GTK_BOX(box), groupLabel_, FALSE, FALSE, 0);
    return box;
}

GtkWidget* SenderWindow::buildQueue()
{
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);

    GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    queueTitle_ = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(queueTitle_), ("<b>" + tr("queue.title") + "</b>").c_str());
    gtk_label_set_ellipsize(GTK_LABEL(queueTitle_), PANGO_ELLIPSIZE_END);
    gtk_widget_set_halign(queueTitle_, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(head), queueTitle_, TRUE, TRUE, 0);

    auto add = [&](const char* icon, const std::string& tip, GCallback cb) {
        GtkWidget* b = iconButton(icon, tip);
        g_signal_connect_swapped(b, "clicked", cb, this);
        gtk_box_pack_start(GTK_BOX(head), b, FALSE, FALSE, 0);
    };
    add("document-open-symbolic", tr("queue.add_files"), G_CALLBACK(+[](SenderWindow* w) { w->addFiles(); }));
    add("folder-open-symbolic", tr("queue.add_folder"), G_CALLBACK(+[](SenderWindow* w) { w->addFolder(); }));
    add("insert-link-symbolic", tr("queue.add_url"), G_CALLBACK(+[](SenderWindow* w) { w->addUrl(); }));
    add("go-up-symbolic", tr("queue.up"), G_CALLBACK(+[](SenderWindow* w) {
            const int r = w->selectedQueueRow();
            if (r > 0) w->sender_.moveInQueue(r, r - 1);
        }));
    add("go-down-symbolic", tr("queue.down"), G_CALLBACK(+[](SenderWindow* w) {
            const int r = w->selectedQueueRow();
            if (r >= 0 && r + 1 < static_cast<int>(w->queue_.size())) w->sender_.moveInQueue(r, r + 1);
        }));
    add("list-remove-symbolic", tr("queue.remove"), G_CALLBACK(+[](SenderWindow* w) {
            const int r = w->selectedQueueRow();
            if (r >= 0) w->sender_.removeFromQueue(r);
        }));
    add("edit-clear-all-symbolic", tr("queue.clear"), G_CALLBACK(+[](SenderWindow* w) { w->sender_.clearQueue(); }));
    gtk_box_pack_start(GTK_BOX(box), head, FALSE, FALSE, 0);

    queueStore_ = gtk_list_store_new(COL_COUNT, G_TYPE_STRING, G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING);
    queueView_ = gtk_tree_view_new_with_model(GTK_TREE_MODEL(queueStore_));
    g_object_unref(queueStore_);
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(queueView_), FALSE);
    auto col = [this](int c, bool expand) {
        GtkCellRenderer* r = gtk_cell_renderer_text_new();
        if (c == COL_DETAIL) g_object_set(r, "foreground", "#7d8b99", nullptr);
        if (c == COL_TITLE) g_object_set(r, "ellipsize", PANGO_ELLIPSIZE_END, nullptr);
        GtkTreeViewColumn* column = gtk_tree_view_column_new_with_attributes("", r, "text", c, nullptr);
        gtk_tree_view_column_set_expand(column, expand);
        gtk_tree_view_append_column(GTK_TREE_VIEW(queueView_), column);
    };
    col(COL_MARK, false);
    col(COL_INDEX, false);
    col(COL_TITLE, true);
    col(COL_DETAIL, false);
    g_signal_connect(queueView_, "row-activated", G_CALLBACK(&SenderWindow::onRowActivated), this);

    // Arrastrar y soltar archivos desde el explorador
    gtk_drag_dest_set(queueView_, GTK_DEST_DEFAULT_ALL, nullptr, 0, GDK_ACTION_COPY);
    gtk_drag_dest_add_uri_targets(queueView_);
    g_signal_connect(queueView_, "drag-data-received", G_CALLBACK(&SenderWindow::onDragData), this);

    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_container_add(GTK_CONTAINER(scroll), queueView_);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);

    queueHint_ = gtk_label_new(tr("queue.hint").c_str());
    gtk_style_context_add_class(gtk_widget_get_style_context(queueHint_), "dim");
    gtk_box_pack_start(GTK_BOX(box), queueHint_, FALSE, FALSE, 0);
    return box;
}

GtkWidget* SenderWindow::buildPlayer()
{
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);

    GtkWidget* titleRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    nowTitle_ = gtk_label_new("");
    gtk_label_set_ellipsize(GTK_LABEL(nowTitle_), PANGO_ELLIPSIZE_END);
    gtk_widget_set_halign(nowTitle_, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(nowTitle_), "now-title");
    nowState_ = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(nowState_), "dim");
    gtk_box_pack_start(GTK_BOX(titleRow), nowTitle_, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(titleRow), nowState_, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), titleRow, FALSE, FALSE, 0);

    GtkWidget* seekRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    posLabel_ = gtk_label_new("0:00:00");
    durLabel_ = gtk_label_new("0:00:00");
    seek_ = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 1);
    gtk_scale_set_draw_value(GTK_SCALE(seek_), FALSE);
    g_signal_connect(seek_, "change-value", G_CALLBACK(&SenderWindow::onSeekChange), this);
    gtk_box_pack_start(GTK_BOX(seekRow), posLabel_, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(seekRow), seek_, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(seekRow), durLabel_, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), seekRow, FALSE, FALSE, 0);

    GtkWidget* ctl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    auto btn = [&](const char* icon, const std::string& tip, GCallback cb) {
        GtkWidget* b = iconButton(icon, tip);
        g_signal_connect_swapped(b, "clicked", cb, this);
        gtk_box_pack_start(GTK_BOX(ctl), b, FALSE, FALSE, 0);
        return b;
    };
    btn("media-skip-backward-symbolic", tr("player.prev"), G_CALLBACK(+[](SenderWindow* w) { w->sender_.previous(); }));
    playButton_ = btn("media-playback-start-symbolic", tr("player.play"),
                      G_CALLBACK(+[](SenderWindow* w) { w->sender_.togglePause(); }));
    playIcon_ = gtk_button_get_image(GTK_BUTTON(playButton_));
    btn("media-playback-stop-symbolic", tr("player.stop"), G_CALLBACK(+[](SenderWindow* w) { w->sender_.stopPlayback(); }));
    btn("media-skip-forward-symbolic", tr("player.next"), G_CALLBACK(+[](SenderWindow* w) { w->sender_.next(); }));

    GtkWidget* spacer = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(ctl), spacer, TRUE, TRUE, 0);
    muteButton_ = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(muteButton_), gtk_image_new_from_icon_name("audio-volume-high-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(muteButton_, tr("player.mute").c_str());
    g_signal_connect(muteButton_, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer self) {
                         auto* w = static_cast<SenderWindow*>(self);
                         if (!w->updating_) w->sender_.setMute(gtk_toggle_button_get_active(b));
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(ctl), muteButton_, FALSE, FALSE, 0);
    volume_ = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
    gtk_scale_set_draw_value(GTK_SCALE(volume_), FALSE);
    gtk_widget_set_size_request(volume_, 160, -1);
    gtk_widget_set_tooltip_text(volume_, tr("player.volume").c_str());
    g_signal_connect(volume_, "value-changed", G_CALLBACK(&SenderWindow::onVolumeChanged), this);
    gtk_box_pack_start(GTK_BOX(ctl), volume_, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), ctl, FALSE, FALSE, 0);

    tracksBox_ = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(tracksBox_), gtk_label_new(tr("player.audio").c_str()), FALSE, FALSE, 0);
    audioCombo_ = gtk_combo_box_text_new();
    gtk_widget_set_size_request(audioCombo_, 220, -1);
    g_signal_connect(audioCombo_, "changed", G_CALLBACK(&SenderWindow::onAudioChanged), this);
    gtk_box_pack_start(GTK_BOX(tracksBox_), audioCombo_, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tracksBox_), gtk_label_new(tr("player.subtitles").c_str()), FALSE, FALSE, 8);
    subsCombo_ = gtk_combo_box_text_new();
    gtk_widget_set_size_request(subsCombo_, 220, -1);
    g_signal_connect(subsCombo_, "changed", G_CALLBACK(&SenderWindow::onSubsChanged), this);
    gtk_box_pack_start(GTK_BOX(tracksBox_), subsCombo_, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), tracksBox_, FALSE, FALSE, 0);

    // Ajustes de la sesión (no se guardan): tamaño y retraso de subtítulos, velocidad, apagado.
    settingsBox_ = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    auto stepper = [&](const std::string& label, GtkWidget*& boxOut, GtkWidget*& valueOut, const char* minus,
                       const char* plus, GCallback down, GCallback up) {
        boxOut = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_box_pack_start(GTK_BOX(boxOut), gtk_label_new(label.c_str()), FALSE, FALSE, 0);
        GtkWidget* d = gtk_button_new_with_label(minus);
        g_signal_connect_swapped(d, "clicked", down, this);
        valueOut = gtk_label_new("");
        gtk_label_set_width_chars(GTK_LABEL(valueOut), 6);
        GtkWidget* u = gtk_button_new_with_label(plus);
        g_signal_connect_swapped(u, "clicked", up, this);
        gtk_box_pack_start(GTK_BOX(boxOut), d, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(boxOut), valueOut, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(boxOut), u, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(settingsBox_), boxOut, FALSE, FALSE, 0);
    };
    stepper(tr("player.sub_size"), subSizeBox_, subSizeLabel_, "A−", "A+",
            G_CALLBACK(+[](SenderWindow* w) { w->sender_.setSubtitleScale(std::max(0.3, std::round((w->status_.subtitleScale - 0.1) * 10) / 10)); }),
            G_CALLBACK(+[](SenderWindow* w) { w->sender_.setSubtitleScale(std::min(4.0, std::round((w->status_.subtitleScale + 0.1) * 10) / 10)); }));
    stepper(tr("player.sub_delay"), subDelayBox_, subDelayLabel_, "−0.1", "+0.1",
            G_CALLBACK(+[](SenderWindow* w) { w->sender_.setSubtitleDelay(std::round((w->status_.subtitleDelay - 0.1) * 10) / 10); }),
            G_CALLBACK(+[](SenderWindow* w) { w->sender_.setSubtitleDelay(std::round((w->status_.subtitleDelay + 0.1) * 10) / 10); }));

    speedBox_ = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_pack_start(GTK_BOX(speedBox_), gtk_label_new(tr("player.speed").c_str()), FALSE, FALSE, 0);
    speedCombo_ = gtk_combo_box_text_new();
    for (const char* v : {"0.75", "1", "1.25", "1.5", "1.75", "2"})
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(speedCombo_), v, (std::string(v) + "×").c_str());
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(speedCombo_), "1");
    g_signal_connect(speedCombo_, "changed", G_CALLBACK(&SenderWindow::onSpeedChanged), this);
    gtk_box_pack_start(GTK_BOX(speedBox_), speedCombo_, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(settingsBox_), speedBox_, FALSE, FALSE, 0);

    GtkWidget* sleepBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_pack_start(GTK_BOX(sleepBox), gtk_label_new(tr("player.sleep").c_str()), FALSE, FALSE, 0);
    sleepCombo_ = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(sleepCombo_), "off", tr("sleep.off").c_str());
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(sleepCombo_), "after", tr("sleep.after").c_str());
    for (int m : {15, 30, 45, 60, 90, 120})
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(sleepCombo_), std::to_string(m).c_str(), (std::to_string(m) + " min").c_str());
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(sleepCombo_), "off");
    g_signal_connect(sleepCombo_, "changed", G_CALLBACK(&SenderWindow::onSleepChanged), this);
    gtk_box_pack_start(GTK_BOX(sleepBox), sleepCombo_, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(settingsBox_), sleepBox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), settingsBox_, FALSE, FALSE, 0);
    return box;
}

// =============================================================================
// Avisos del núcleo
// =============================================================================
void SenderWindow::onDevices(std::vector<DeviceInfo> list)
{
    devices_ = std::move(list);
    updating_ = true;
    GList* children = gtk_container_get_children(GTK_CONTAINER(deviceList_));
    for (GList* c = children; c; c = c->next) gtk_widget_destroy(GTK_WIDGET(c->data));
    g_list_free(children);

    GtkListBoxRow* toSelect = nullptr;
    for (size_t i = 0; i < devices_.size(); ++i) {
        const auto& d = devices_[i];
        GtkWidget* row = gtk_list_box_row_new();
        GtkWidget* b = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_container_set_border_width(GTK_CONTAINER(b), 6);
        GtkWidget* name = gtk_label_new(d.name.c_str());
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_widget_set_halign(name, GTK_ALIGN_START);
        std::string sub = d.address;
        if (!d.model.empty() && d.model != d.name) sub = d.model + " · " + sub;
        GtkWidget* detail = gtk_label_new(sub.c_str());
        gtk_widget_set_halign(detail, GTK_ALIGN_START);
        gtk_style_context_add_class(gtk_widget_get_style_context(detail), "dim");
        gtk_box_pack_start(GTK_BOX(b), name, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(b), detail, FALSE, FALSE, 0);
        if (d.pintaTV) {
            GtkWidget* badge = gtk_label_new(tr("devices.pintatv").c_str());
            gtk_widget_set_halign(badge, GTK_ALIGN_START);
            gtk_style_context_add_class(gtk_widget_get_style_context(badge), "badge");
            gtk_box_pack_start(GTK_BOX(b), badge, FALSE, FALSE, 0);
        }
        // «También»: reproduce lo mismo que el dispositivo elegido (grupo).
        GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_box_pack_start(GTK_BOX(line), b, TRUE, TRUE, 0);
        GtkWidget* also = gtk_check_button_new_with_label(tr("devices.also").c_str());
        gtk_widget_set_tooltip_text(also, tr("devices.also_tip").c_str());
        gtk_widget_set_valign(also, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_end(also, 6);
        g_object_set_data_full(G_OBJECT(also), "id", g_strdup(d.id.c_str()), g_free);
        g_signal_connect(also, "toggled", G_CALLBACK(&SenderWindow::onAlsoToggled), this);
        gtk_box_pack_end(GTK_BOX(line), also, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(row), line);
        g_object_set_data(G_OBJECT(row), "also", also);
        g_object_set_data(G_OBJECT(row), "index", GINT_TO_POINTER(static_cast<int>(i)));
        gtk_list_box_insert(GTK_LIST_BOX(deviceList_), row, -1);
        if (d.id == selectedId_) toSelect = GTK_LIST_BOX_ROW(row);
    }
    gtk_widget_show_all(deviceList_);
    if (toSelect) gtk_list_box_select_row(GTK_LIST_BOX(deviceList_), toSelect);
    refreshAlsoChecks();
    updating_ = false;

    gtk_widget_set_visible(deviceHint_, devices_.empty());
    // Se vuelve a elegir el último dispositivo usado en cuanto aparece.
    if (selectedId_.empty() && !userPicked_ && !settings_.lastDevice.empty()) {
        for (size_t i = 0; i < devices_.size(); ++i) {
            if (devices_[i].id != settings_.lastDevice) continue;
            GtkListBoxRow* row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(deviceList_), static_cast<int>(i));
            if (row) gtk_list_box_select_row(GTK_LIST_BOX(deviceList_), row);
        }
    }
}

void SenderWindow::onDeviceSelected(GtkListBox*, GtkListBoxRow* row, gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    if (w->updating_ || !row) return;
    const int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "index"));
    if (i < 0 || i >= static_cast<int>(w->devices_.size())) return;
    const DeviceInfo& d = w->devices_[static_cast<size_t>(i)];
    if (d.id == w->selectedId_) return;
    w->selectedId_ = d.id;
    if (w->groupIds_.erase(d.id)) w->sender_.setGroup({w->groupIds_.begin(), w->groupIds_.end()});
    w->updating_ = true;
    w->refreshAlsoChecks();
    w->updating_ = false;
    w->userPicked_ = true;
    w->settings_.lastDevice = d.id;
    w->settings_.save();
    w->sender_.selectDevice(d.id);
    w->setStatusText(d.name + " · " + d.address);
    // Archivos añadidos antes de elegir el dispositivo (p. ej. "Abrir con…"): se empieza ya.
    if (w->autoPlayPending_ && !w->queue_.empty()) w->sender_.playIndex(0);
    w->autoPlayPending_ = false;
}

void SenderWindow::onQueue(std::vector<QueueItem> q, int current, QueueInfo info)
{
    queue_ = std::move(q);
    current_ = current;
    queueInfo_ = std::move(info);
    const std::string head = queueInfo_.remote ? trf("queue.remote", queueInfo_.ownerName) : tr("queue.title");
    gchar* esc = g_markup_escape_text(head.c_str(), -1);
    gtk_label_set_markup(GTK_LABEL(queueTitle_), (std::string("<b>") + esc + "</b>").c_str());
    g_free(esc);
    gtk_widget_set_tooltip_text(queueTitle_, queueInfo_.remote ? tr("queue.remote_hint").c_str() : nullptr);
    if (saveListItem_) gtk_widget_set_sensitive(saveListItem_, !queueInfo_.remote && !queue_.empty());
    const int sel = selectedQueueRow();
    gtk_list_store_clear(queueStore_);
    for (size_t i = 0; i < queue_.size(); ++i) {
        const auto& it = queue_[i];
        std::string detail = (it.isLocal() || !it.file.name.empty()) ? std::string() : tr("queue.link");
        const size_t nsubs = static_cast<size_t>(it.subtitleCount());
        if (nsubs)
            detail += (detail.empty() ? "" : " · ") + std::to_string(nsubs) + " " +
                      tr(nsubs == 1 ? "queue.subtitle" : "queue.subtitles");
        GtkTreeIter iter;
        gtk_list_store_append(queueStore_, &iter);
        gtk_list_store_set(queueStore_, &iter, COL_MARK, static_cast<int>(i) == current ? "▶" : "", COL_INDEX,
                           static_cast<int>(i) + 1, COL_TITLE, it.title.c_str(), COL_DETAIL, detail.c_str(), -1);
    }
    if (sel >= 0 && sel < static_cast<int>(queue_.size())) {
        GtkTreePath* p = gtk_tree_path_new_from_indices(sel, -1);
        gtk_tree_selection_select_path(gtk_tree_view_get_selection(GTK_TREE_VIEW(queueView_)), p);
        gtk_tree_path_free(p);
    }
    gtk_widget_set_visible(queueHint_, queue_.empty());
}

void SenderWindow::refreshAlsoChecks()
{
    GList* rows = gtk_container_get_children(GTK_CONTAINER(deviceList_));
    for (GList* r = rows; r; r = r->next) {
        auto* also = static_cast<GtkWidget*>(g_object_get_data(G_OBJECT(r->data), "also"));
        if (!also) continue;
        const char* id = static_cast<const char*>(g_object_get_data(G_OBJECT(also), "id"));
        const bool isSelected = id && selectedId_ == id;
        gtk_widget_set_sensitive(also, !selectedId_.empty() && !isSelected);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(also), id && !isSelected && groupIds_.count(id));
    }
    g_list_free(rows);
}

void SenderWindow::onAlsoToggled(GtkToggleButton* b, gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    if (w->updating_) return;
    const char* id = static_cast<const char*>(g_object_get_data(G_OBJECT(b), "id"));
    if (!id || w->selectedId_ == id) return;
    if (gtk_toggle_button_get_active(b)) w->groupIds_.insert(id);
    else w->groupIds_.erase(id);
    w->sender_.setGroup({w->groupIds_.begin(), w->groupIds_.end()});
}

void SenderWindow::updateGroup(const Status& s)
{
    if (s.group.empty()) {
        gtk_widget_hide(groupLabel_);
        return;
    }
    std::string text = tr("group.title");
    for (const auto& g : s.group) {
        std::string line;
        if (!g.reachable) line = tr("group.unreachable");
        else if (g.offsetKnown && g.synced) line = tr("group.synced");
        else if (g.offsetKnown) {
            const double r = std::round(g.offset * 10.0) / 10.0;
            line = trf(r >= 0 ? "group.ahead" : "group.behind", vtv::util::formatDouble(std::fabs(r), 1));
        } else if (!g.state.empty() && g.state != "PLAYING") line = tr("state." + g.state);
        else line = tr("group.waiting");
        text += "\n• " + g.name + ": " + line;
    }
    gtk_label_set_text(GTK_LABEL(groupLabel_), text.c_str());
    gtk_widget_show(groupLabel_);
}

void SenderWindow::onStatus(Status s)
{
    status_ = std::move(s);
    updating_ = true;
    updateGroup(status_);

    // Título y estado
    std::string title;
    if (status_.current >= 0 && status_.current < static_cast<int>(queue_.size()))
        title = queue_[static_cast<size_t>(status_.current)].title;
    gtk_label_set_text(GTK_LABEL(nowTitle_), title.c_str());
    std::string state;
    if (status_.deviceId.empty()) state = "";
    else if (!status_.reachable) state = tr("state.unreachable");
    else state = tr(status_.state.empty() ? std::string("state.unknown") : "state." + status_.state);
    gtk_label_set_text(GTK_LABEL(nowState_), state.c_str());

    // Posición (no se toca mientras el usuario arrastra la barra)
    if (!seekTimer_) {
        const double dur = status_.duration > 0 ? status_.duration : 1;
        gtk_range_set_range(GTK_RANGE(seek_), 0, dur);
        gtk_range_set_value(GTK_RANGE(seek_), std::min(status_.position, dur));
        gtk_label_set_text(GTK_LABEL(posLabel_), vtv::util::formatTime(status_.position).c_str());
    }
    gtk_label_set_text(GTK_LABEL(durLabel_), vtv::util::formatTime(status_.duration).c_str());
    gtk_widget_set_sensitive(seek_, status_.duration > 0);

    const bool playing = status_.state == "PLAYING" || status_.state == "TRANSITIONING";
    gtk_image_set_from_icon_name(GTK_IMAGE(playIcon_), playing ? "media-playback-pause-symbolic" : "media-playback-start-symbolic",
                                 GTK_ICON_SIZE_BUTTON);

    if (status_.volume >= 0 && !gtk_widget_has_focus(volume_)) gtk_range_set_value(GTK_RANGE(volume_), status_.volume);
    gtk_widget_set_sensitive(volume_, status_.volume >= 0);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(muteButton_), status_.muted);
    gtk_button_set_image(GTK_BUTTON(muteButton_),
                         gtk_image_new_from_icon_name(status_.muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic",
                                                      GTK_ICON_SIZE_BUTTON));
    updateTracks(status_);
    updateSettings(status_);
    updating_ = false;

    if (!status_.error.empty()) setStatusText(tr(status_.error) + (status_.errorDetail.empty() ? "" : " (" + status_.errorDetail + ")"));
}

void SenderWindow::updateTracks(const Status& s)
{
    std::string key;
    for (const auto& t : s.tracks) key += std::to_string(static_cast<int>(t.type)) + ":" + std::to_string(t.id) + (t.selected ? "*" : "") + "|";
    if (key == tracksKey_) return;
    tracksKey_ = key;

    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(audioCombo_));
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(subsCombo_));
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(subsCombo_), "-1", tr("player.off").c_str());
    std::string audioSel, subSel = "-1";
    int nAudio = 0, nSubs = 0;
    for (const auto& t : s.tracks) {
        const std::string id = std::to_string(t.id);
        if (t.type == vtv::TrackInfo::Type::Audio) {
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(audioCombo_), id.c_str(), vtv::trackLabel(t).c_str());
            if (t.selected) audioSel = id;
            ++nAudio;
        } else {
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(subsCombo_), id.c_str(), vtv::trackLabel(t).c_str());
            if (t.selected) subSel = id;
            ++nSubs;
        }
    }
    if (!audioSel.empty()) gtk_combo_box_set_active_id(GTK_COMBO_BOX(audioCombo_), audioSel.c_str());
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(subsCombo_), subSel.c_str());
    gtk_widget_set_sensitive(audioCombo_, nAudio > 1);
    gtk_widget_set_visible(tracksBox_, nAudio > 0 || nSubs > 0);
}

void SenderWindow::updateSettings(const Status& s)
{
    bool hasSubs = false;
    for (const auto& t : s.tracks) hasSubs = hasSubs || t.type == vtv::TrackInfo::Type::Subtitle;
    gtk_widget_set_visible(subSizeBox_, s.caps.subtitleScale && hasSubs);
    gtk_widget_set_visible(subDelayBox_, s.caps.subtitleDelay && hasSubs);
    gtk_widget_set_visible(speedBox_, s.caps.speed);
    gtk_label_set_text(GTK_LABEL(subSizeLabel_), (std::to_string(static_cast<int>(std::lround(s.subtitleScale * 100))) + " %").c_str());
    gtk_label_set_text(GTK_LABEL(subDelayLabel_), vtv::util::formatDouble(s.subtitleDelay, 1).c_str());
    if (!gtk_widget_has_focus(speedCombo_)) {
        std::string id = vtv::util::formatDouble(s.speed, 2);
        while (id.find('.') != std::string::npos && (id.back() == '0' || id.back() == '.')) id.pop_back();
        if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(speedCombo_), id.c_str())) {
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(speedCombo_), id.c_str(), (id + "×").c_str());
            gtk_combo_box_set_active_id(GTK_COMBO_BOX(speedCombo_), id.c_str());
        }
    }
    // Apagado: con temporizador se muestra el tiempo que queda en una opción aparte.
    GtkComboBoxText* sc = GTK_COMBO_BOX_TEXT(sleepCombo_);
    GtkTreeModel* model = gtk_combo_box_get_model(GTK_COMBO_BOX(sleepCombo_));
    const bool hasLive = gtk_tree_model_iter_n_children(model, nullptr) > 8;
    if (s.sleep == vtv::sender::Sleep::Timer) {
        const std::string left = trf("sleep.left", vtv::util::formatTime(s.sleepRemaining));
        if (hasLive) gtk_combo_box_text_remove(sc, 2);
        gtk_combo_box_text_insert(sc, 2, "live", left.c_str());
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(sleepCombo_), "live");
    } else {
        if (hasLive) gtk_combo_box_text_remove(sc, 2);
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(sleepCombo_), s.sleep == vtv::sender::Sleep::AfterCurrent ? "after" : "off");
    }
    gtk_widget_set_sensitive(settingsBox_, !s.deviceId.empty());
}

// =============================================================================
// Señales
// =============================================================================
void SenderWindow::onSpeedChanged(GtkComboBox* c, gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    const char* id = gtk_combo_box_get_active_id(c);
    if (!w->updating_ && id) w->sender_.setSpeed(std::atof(id));
}

void SenderWindow::onSleepChanged(GtkComboBox* c, gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    const char* id = gtk_combo_box_get_active_id(c);
    if (w->updating_ || !id) return;
    const std::string v = id;
    if (v == "live") return;
    if (v == "off") w->sender_.setSleep(vtv::sender::Sleep::Off);
    else if (v == "after") w->sender_.setSleep(vtv::sender::Sleep::AfterCurrent);
    else w->sender_.setSleep(vtv::sender::Sleep::Timer, std::atoi(id));
}
void SenderWindow::onRowActivated(GtkTreeView*, GtkTreePath* path, GtkTreeViewColumn*, gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    const gint* idx = gtk_tree_path_get_indices(path);
    if (idx) w->sender_.playIndex(idx[0]);
}

gboolean SenderWindow::onSeekChange(GtkRange*, GtkScrollType, gdouble value, gpointer self)
{
    // Se envía la búsqueda 300 ms después del último movimiento (no en cada píxel).
    auto* w = static_cast<SenderWindow*>(self);
    w->pendingSeek_ = value;
    gtk_label_set_text(GTK_LABEL(w->posLabel_), vtv::util::formatTime(value).c_str());
    if (w->seekTimer_) g_source_remove(w->seekTimer_);
    w->seekTimer_ = g_timeout_add(
        300,
        [](gpointer d) -> gboolean {
            auto* win = static_cast<SenderWindow*>(d);
            win->seekTimer_ = 0;
            if (win->pendingSeek_ >= 0) win->sender_.seek(win->pendingSeek_);
            win->pendingSeek_ = -1;
            return G_SOURCE_REMOVE;
        },
        w);
    return FALSE;
}

void SenderWindow::onVolumeChanged(GtkRange* r, gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    if (!w->updating_) w->sender_.setVolume(static_cast<int>(gtk_range_get_value(r) + 0.5));
}

void SenderWindow::onAudioChanged(GtkComboBox* c, gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    const char* id = gtk_combo_box_get_active_id(c);
    if (!w->updating_ && id) w->sender_.selectTrack(vtv::TrackInfo::Type::Audio, std::atoi(id));
}

void SenderWindow::onSubsChanged(GtkComboBox* c, gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    const char* id = gtk_combo_box_get_active_id(c);
    if (!w->updating_ && id) w->sender_.selectTrack(vtv::TrackInfo::Type::Subtitle, std::atoi(id));
}

void SenderWindow::onDragData(GtkWidget*, GdkDragContext* ctx, gint, gint, GtkSelectionData* data, guint, guint time,
                              gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    std::vector<std::string> paths;
    if (gchar** uris = gtk_selection_data_get_uris(data)) {
        for (gchar** u = uris; *u; ++u) {
            if (gchar* f = g_filename_from_uri(*u, nullptr, nullptr)) {
                // En Windows GLib usa UTF-8 para los nombres de archivo.
                gchar* utf8 = g_filename_to_utf8(f, -1, nullptr, nullptr, nullptr);
                paths.emplace_back(utf8 ? utf8 : f);
                g_free(utf8);
                g_free(f);
            }
        }
        g_strfreev(uris);
    }
    w->addPaths(paths);
    gtk_drag_finish(ctx, !paths.empty(), FALSE, time);
}

gboolean SenderWindow::onKey(GtkWidget*, GdkEventKey* ev, gpointer self)
{
    auto* w = static_cast<SenderWindow*>(self);
    // Solo atajos que no chocan con escribir en un campo.
    switch (ev->keyval) {
    case GDK_KEY_F5: w->sender_.refresh(); return TRUE;
    case GDK_KEY_Delete:
        if (gtk_widget_has_focus(w->queueView_)) {
            const int r = w->selectedQueueRow();
            if (r >= 0) w->sender_.removeFromQueue(r);
            return TRUE;
        }
        return FALSE;
    default: return FALSE;
    }
}

// =============================================================================
// Acciones
// =============================================================================
int SenderWindow::selectedQueueRow() const
{
    GtkTreeModel* model = nullptr;
    GtkTreeIter iter;
    if (!gtk_tree_selection_get_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(queueView_)), &model, &iter)) return -1;
    GtkTreePath* p = gtk_tree_model_get_path(model, &iter);
    const int r = gtk_tree_path_get_indices(p)[0];
    gtk_tree_path_free(p);
    return r;
}

void SenderWindow::addPaths(const std::vector<std::string>& utf8Paths)
{
    std::vector<QueueItem> items;
    for (const auto& p : utf8Paths) {
        const auto path = vtv::util::u8path(p);
        const std::string name = vtv::util::pathToUtf8(path.filename());
        std::error_code ec;
        if (std::filesystem::is_directory(path, ec)) {
            // Carpeta: sus vídeos y audios en orden natural, con sus subtítulos.
            for (auto& it : QueueItem::fromFolder(path)) items.push_back(std::move(it));
            continue;
        }
        if (hasExtension(name, {"m3u", "m3u8"})) {
            std::string text;
            if (vtv::util::readFile(path, text))
                for (auto& it : vtv::sender::parseM3u(text, path.parent_path())) items.push_back(std::move(it));
            else
                showError(tr("error.list_read"));
            continue;
        }
        // Los subtítulos sueltos no se añaden como elementos (ya van con su vídeo).
        if (hasExtension(name, {"srt", "vtt", "ass", "ssa"})) continue;
        items.push_back(QueueItem::fromPath(path));
    }
    if (items.empty()) {
        if (!utf8Paths.empty()) setStatusText(tr("queue.nothing_found"));
        return;
    }
    {
        const auto first = vtv::util::u8path(utf8Paths.front());
        std::error_code ec;
        settings_.lastFolder = vtv::util::pathToUtf8(std::filesystem::is_directory(first, ec) ? first : first.parent_path());
    }
    settings_.save();
    // Si la cola estaba vacía y hay un dispositivo, se empieza a reproducir.
    const bool playNow = queue_.empty() && !selectedId_.empty();
    if (queue_.empty() && selectedId_.empty()) autoPlayPending_ = true;
    sender_.addToQueue(std::move(items), playNow);
}

void SenderWindow::addFiles()
{
    GtkWidget* dlg = gtk_file_chooser_dialog_new(tr("files.title").c_str(), GTK_WINDOW(window_), GTK_FILE_CHOOSER_ACTION_OPEN,
                                                 tr("button.cancel").c_str(), GTK_RESPONSE_CANCEL, tr("button.add").c_str(),
                                                 GTK_RESPONSE_ACCEPT, nullptr);
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(dlg), TRUE);
    GtkFileFilter* media = gtk_file_filter_new();
    gtk_file_filter_set_name(media, tr("files.media").c_str());
    for (const char* ext : {"mkv", "mp4", "m4v", "avi", "mov", "webm", "wmv", "ts", "m2ts", "mpg", "mpeg", "flv", "3gp", "ogv",
                            "mp3", "m4a", "aac", "flac", "wav", "ogg", "opus", "wma", "jpg", "jpeg", "png", "gif", "bmp",
                            "webp"}) {
        // Minúsculas y mayúsculas (el filtro distingue entre ellas).
        gtk_file_filter_add_pattern(media, (std::string("*.") + ext).c_str());
        std::string up = ext;
        for (char& c : up) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
        gtk_file_filter_add_pattern(media, ("*." + up).c_str());
    }
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), media);
    GtkFileFilter* all = gtk_file_filter_new();
    gtk_file_filter_set_name(all, tr("files.all").c_str());
    gtk_file_filter_add_pattern(all, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), all);
    if (!settings_.lastFolder.empty()) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), settings_.lastFolder.c_str());

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        std::vector<std::string> paths;
        GSList* files = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(dlg));
        for (GSList* f = files; f; f = f->next) {
            gchar* utf8 = g_filename_to_utf8(static_cast<const char*>(f->data), -1, nullptr, nullptr, nullptr);
            paths.emplace_back(utf8 ? utf8 : static_cast<const char*>(f->data));
            g_free(utf8);
        }
        g_slist_free_full(files, g_free);
        addPaths(paths);
    }
    gtk_widget_destroy(dlg);
}

void SenderWindow::addFolder()
{
    GtkWidget* dlg = gtk_file_chooser_dialog_new(tr("folder.title").c_str(), GTK_WINDOW(window_),
                                                 GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, tr("button.cancel").c_str(),
                                                 GTK_RESPONSE_CANCEL, tr("button.add").c_str(), GTK_RESPONSE_ACCEPT, nullptr);
    if (!settings_.lastFolder.empty()) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), settings_.lastFolder.c_str());
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        if (gchar* f = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg))) {
            gchar* utf8 = g_filename_to_utf8(f, -1, nullptr, nullptr, nullptr);
            const std::string path = utf8 ? utf8 : f;
            g_free(utf8);
            g_free(f);
            gtk_widget_destroy(dlg);
            addPaths({path});
            return;
        }
    }
    gtk_widget_destroy(dlg);
}

namespace {
GtkFileFilter* playlistFilter()
{
    GtkFileFilter* f = gtk_file_filter_new();
    gtk_file_filter_set_name(f, tr("list.filter").c_str());
    for (const char* p : {"*.m3u", "*.m3u8", "*.M3U", "*.M3U8"}) gtk_file_filter_add_pattern(f, p);
    return f;
}
} // namespace

void SenderWindow::openList()
{
    GtkWidget* dlg = gtk_file_chooser_dialog_new(tr("list.open_title").c_str(), GTK_WINDOW(window_), GTK_FILE_CHOOSER_ACTION_OPEN,
                                                 tr("button.cancel").c_str(), GTK_RESPONSE_CANCEL, tr("button.add").c_str(),
                                                 GTK_RESPONSE_ACCEPT, nullptr);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), playlistFilter());
    if (!settings_.lastFolder.empty()) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), settings_.lastFolder.c_str());
    std::string path;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        if (gchar* f = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg))) {
            gchar* utf8 = g_filename_to_utf8(f, -1, nullptr, nullptr, nullptr);
            path = utf8 ? utf8 : f;
            g_free(utf8);
            g_free(f);
        }
    }
    gtk_widget_destroy(dlg);
    if (!path.empty()) addPaths({path});
}

void SenderWindow::saveList()
{
    if (queueInfo_.remote || queue_.empty()) return;
    GtkWidget* dlg = gtk_file_chooser_dialog_new(tr("list.save_title").c_str(), GTK_WINDOW(window_), GTK_FILE_CHOOSER_ACTION_SAVE,
                                                 tr("button.cancel").c_str(), GTK_RESPONSE_CANCEL, tr("button.save").c_str(),
                                                 GTK_RESPONSE_ACCEPT, nullptr);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), playlistFilter());
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), (tr("list.default_name") + ".m3u8").c_str());
    if (!settings_.lastFolder.empty()) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), settings_.lastFolder.c_str());
    std::string path;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        if (gchar* f = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg))) {
            gchar* utf8 = g_filename_to_utf8(f, -1, nullptr, nullptr, nullptr);
            path = utf8 ? utf8 : f;
            g_free(utf8);
            g_free(f);
        }
    }
    gtk_widget_destroy(dlg);
    if (path.empty()) return;
    if (!hasExtension(path, {"m3u", "m3u8"})) path += ".m3u8";
    if (vtv::util::writeFileAtomic(vtv::util::u8path(path), vtv::sender::toM3u(queue_)))
        setStatusText(trf("list.saved", path));
    else
        showError(tr("error.list_write"));
}

void SenderWindow::addUrl()
{
    GtkWidget* dlg = gtk_dialog_new_with_buttons(tr("url.title").c_str(), GTK_WINDOW(window_), GTK_DIALOG_MODAL,
                                                 tr("button.cancel").c_str(), GTK_RESPONSE_CANCEL, tr("button.add").c_str(),
                                                 GTK_RESPONSE_ACCEPT, nullptr);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    GtkWidget* grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 14);
    GtkWidget* url = gtk_entry_new();
    gtk_entry_set_activates_default(GTK_ENTRY(url), TRUE);
    gtk_widget_set_size_request(url, 460, -1);
    GtkWidget* name = gtk_entry_new();
    gtk_entry_set_activates_default(GTK_ENTRY(name), TRUE);
    GtkWidget* l1 = gtk_label_new(tr("url.label").c_str());
    GtkWidget* l2 = gtk_label_new(tr("url.name").c_str());
    gtk_widget_set_halign(l1, GTK_ALIGN_START);
    gtk_widget_set_halign(l2, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), l1, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), url, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), l2, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), name, 1, 1, 1, 1);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dlg))), grid, TRUE, TRUE, 0);
    gtk_widget_show_all(dlg);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        const std::string u(vtv::util::trim(gtk_entry_get_text(GTK_ENTRY(url))));
        const std::string scheme = vtv::util::urlScheme(u);
        if (scheme == "http" || scheme == "https" || scheme == "rtsp" || scheme == "rtmp" || scheme == "mms") {
            std::vector<QueueItem> items{QueueItem::fromUrl(u, gtk_entry_get_text(GTK_ENTRY(name)))};
            sender_.addToQueue(std::move(items), queue_.empty() && !selectedId_.empty());
        } else {
            showError(tr("error.url"));
        }
    }
    gtk_widget_destroy(dlg);
}

void SenderWindow::setStatusText(const std::string& text) { gtk_label_set_text(GTK_LABEL(statusBar_), text.c_str()); }

void SenderWindow::setLanguage(const std::string& lang)
{
    if (lang == settings_.language) return;
    settings_.language = lang;
    if (!settings_.save()) {
        showError(tr("error.settings_write"));
        return;
    }
    GtkWidget* d = gtk_message_dialog_new(GTK_WINDOW(window_), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "%s",
                                          tr("language.restart").c_str());
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

void SenderWindow::showAbout()
{
    const char* authors[] = {APP_AUTHOR, nullptr};
    const std::string copyright =
        std::string("Copyright © ") + APP_COPYRIGHT_YEAR + " " + APP_AUTHOR + " (" + APP_ORGANIZATION + ")";
    gtk_show_about_dialog(GTK_WINDOW(window_), "program-name", APP_NAME, "version", APP_VERSION, "comments",
                          tr("about.description").c_str(), "copyright", copyright.c_str(), "license-type",
                          GTK_LICENSE_MIT_X11, "website", APP_WEBSITE, "website-label", "donatellatech.com/Pinta",
                          "authors", authors, nullptr);
}

void SenderWindow::showError(const std::string& msg)
{
    GtkWidget* d = gtk_message_dialog_new(GTK_WINDOW(window_), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "%s",
                                          msg.c_str());
    gtk_window_set_title(GTK_WINDOW(d), tr("error.title").c_str());
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

} // namespace

// =============================================================================
int run(int& argc, char**& argv, AppResources& res, AppSettings& settings, const std::vector<std::string>& files)
{
    gtk_init(&argc, &argv);

    Sender sender;
    SenderWindow win(sender, res, settings);
    // Los avisos llegan en el hilo del núcleo: se copian y se pasan al hilo de GTK.
    sender.setCallbacks(
        [&win](const std::vector<DeviceInfo>& d) { runOnUi([&win, d] { win.onDevices(d); }); },
        [&win](const Status& s) { runOnUi([&win, s] { win.onStatus(s); }); },
        [&win](const std::vector<QueueItem>& q, int cur, const QueueInfo& info) {
            runOnUi([&win, q, cur, info] { win.onQueue(q, cur, info); });
        });
    win.build();
    if (!sender.start(static_cast<uint16_t>(settings.port))) {
        GtkWidget* d = gtk_message_dialog_new(nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "%s",
                                              tr("error.port").c_str());
        gtk_dialog_run(GTK_DIALOG(d));
        gtk_widget_destroy(d);
    }
    if (!files.empty()) win.addPaths(files);
    gtk_main();
    sender.stop();   // primero el núcleo: ya no llegan más avisos
    win.destroy();
    return 0;
}

} // namespace gui
