#include <gtk/gtk.h>
#include <libayatana-appindicator/app-indicator.h>

#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static AppIndicator *indicator = nullptr;
static std::map<std::string, int> g_brightness;  // i2c bus -> current value
static const int STEP = 5;
static const int SCROLL_COMMIT_MS = 150;
static int g_pending_delta = 0;
static guint g_commit_timer = 0;

static void update_icon(int value);
static GtkWidget *build_menu();
static void refresh_displays();

// ---------- ddcutil helpers ----------

static std::string ddcutil_sync(const std::vector<std::string> &args) {
    gchar *stdout_buf = nullptr;
    GError *err = nullptr;
    gchar **argv = g_new0(gchar *, args.size() + 2);
    argv[0] = g_strdup("ddcutil");
    for (size_t i = 0; i < args.size(); i++) argv[i + 1] = g_strdup(args[i].c_str());
    g_spawn_sync(nullptr, argv, nullptr, (GSpawnFlags)G_SPAWN_SEARCH_PATH,
                 nullptr, nullptr, &stdout_buf, nullptr, nullptr, &err);
    g_strfreev(argv);
    std::string out = stdout_buf ? stdout_buf : "";
    g_free(stdout_buf);
    if (err) g_error_free(err);
    return out;
}

static std::vector<std::string> detect_displays() {
    std::vector<std::string> buses;
    std::string out = ddcutil_sync({"detect", "--terse"});
    size_t pos = 0;
    while (pos < out.size()) {
        size_t eol = out.find('\n', pos);
        std::string line = out.substr(pos, (eol == std::string::npos ? out.size() : eol) - pos);
        size_t b = line.find("/dev/i2c-");
        if (b != std::string::npos) {
            std::string bus = line.substr(b + strlen("/dev/i2c-"));
            if (!bus.empty() && bus.find_first_not_of("0123456789") == std::string::npos)
                buses.push_back(bus);
        }
        if (eol == std::string::npos) break;
        pos = eol + 1;
    }
    return buses;
}

static int get_brightness(const std::string &bus) {
    std::string out = ddcutil_sync({"getvcp", "10", "--bus", bus, "--terse"});
    size_t eq = out.find("current value = ");
    if (eq == std::string::npos) return -1;
    return atoi(out.c_str() + eq + strlen("current value = "));
}

static void set_brightness(const std::string &bus, int value) {
    value = CLAMP(value, 0, 100);
    ddcutil_sync({"setvcp", "10", std::to_string(value), "--bus", bus});
    g_brightness[bus] = value;
    update_icon(value);
}

// ---------- UI ----------

static void update_icon(int value) {
    const char *icon = value < 25 ? "display-brightness-low"
                     : value < 75 ? "display-brightness-medium"
                                  : "display-brightness-high";
    app_indicator_set_icon_full(indicator, icon, "Brightness");
    gchar *label = g_strdup_printf("Brightness: %d%%", value);
    app_indicator_set_title(indicator, label);
    g_free(label);
}

static gboolean commit_scroll(gpointer) {
    g_commit_timer = 0;
    int delta = g_pending_delta;
    g_pending_delta = 0;
    if (delta == 0) return G_SOURCE_REMOVE;
    for (auto &kv : g_brightness) {
        int cur = kv.second;
        if (cur < 0) cur = get_brightness(kv.first);
        set_brightness(kv.first, cur + delta);
    }
    return G_SOURCE_REMOVE;
}

static void on_scroll(AppIndicator *, gint delta, GdkScrollDirection dir, gpointer) {
    int d = (delta > 0 || dir == GDK_SCROLL_UP) ? STEP : -STEP;
    g_pending_delta += d;
    if (g_commit_timer) g_source_remove(g_commit_timer);
    g_commit_timer = g_timeout_add(SCROLL_COMMIT_MS, commit_scroll, nullptr);
}

static void on_slider(GtkRange *range, gpointer bus_ptr) {
    const std::string bus = static_cast<const char *>(bus_ptr);
    set_brightness(bus, gtk_range_get_value(range));
}

static void on_refresh(GtkMenuItem *, gpointer) {
    refresh_displays();
}

static void refresh_displays() {
    g_brightness.clear();
    for (const auto &bus : detect_displays())
        g_brightness[bus] = get_brightness(bus);
    update_icon(g_brightness.empty() ? 0 : g_brightness.begin()->second);
    app_indicator_set_menu(indicator, GTK_MENU(build_menu()));
}

static GtkWidget *build_menu() {
    GtkWidget *menu = gtk_menu_new();

    if (g_brightness.empty()) {
        GtkWidget *item = gtk_menu_item_new_with_label("No DDC/CI displays found");
        gtk_widget_set_sensitive(item, FALSE);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    } else {
        for (const auto &kv : g_brightness) {
            gchar *text = g_strdup_printf("Monitor on i2c-%s", kv.first.c_str());
            GtkWidget *lbl = gtk_menu_item_new_with_label(text);
            g_free(text);
            gtk_widget_set_sensitive(lbl, FALSE);
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), lbl);

            GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
            gtk_range_set_value(GTK_RANGE(scale), kv.second < 0 ? 0 : kv.second);
            gtk_widget_set_size_request(scale, 160, -1);
            gtk_scale_set_draw_value(GTK_SCALE(scale), FALSE);
            g_signal_connect(scale, "value-changed", G_CALLBACK(on_slider),
                             (gpointer)g_strdup(kv.first.c_str()));
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), scale);
        }
    }

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    GtkWidget *refresh = gtk_menu_item_new_with_label("Refresh monitors");
    g_signal_connect(refresh, "activate", G_CALLBACK(on_refresh), nullptr);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), refresh);

    GtkWidget *quit = gtk_menu_item_new_with_label("Quit");
    g_signal_connect(quit, "activate", G_CALLBACK(gtk_main_quit), nullptr);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), quit);

    gtk_widget_show_all(menu);
    return menu;
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);

    indicator = app_indicator_new("ddc-brightness-tray",
                                  "display-brightness-symbolic",
                                  APP_INDICATOR_CATEGORY_HARDWARE);
    app_indicator_set_status(indicator, APP_INDICATOR_STATUS_ACTIVE);

    for (const auto &bus : detect_displays())
        g_brightness[bus] = get_brightness(bus);
    update_icon(g_brightness.empty() ? 0 : g_brightness.begin()->second);
    app_indicator_set_menu(indicator, GTK_MENU(build_menu()));

    g_signal_connect(indicator, "scroll-event", G_CALLBACK(on_scroll), nullptr);

    gtk_main();
    return 0;
}
