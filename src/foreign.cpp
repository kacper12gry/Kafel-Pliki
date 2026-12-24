#include "foreign.h"

#include <QGuiApplication>
#include <QWindow>

#if defined(KAFEL_PLIKI_FOREIGN) && __has_include(<QtGui/qguiapplication_platform.h>)
#include <cstring>
#include <qpa/qplatformnativeinterface.h>
#include <wayland-client.h>
#include "xdg-foreign-unstable-v2-client-protocol.h"

void Foreign::setParent(QWindow *window, const QString &handle)
{
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!app || !window || !window->isVisible() || !handle.startsWith(QLatin1String("wayland:"))) return;
    wl_display *display = app->display();
    // nie winId(): w starszym Qt (6.8) to tylko numer okna
    auto *surface = static_cast<wl_surface *>(QGuiApplication::platformNativeInterface()->nativeResourceForWindow("surface", window));
    if (!display || !surface) return;
    // osobna kolejka: zdarzenia Qt zostają u Qt
    wl_event_queue *queue = wl_display_create_queue(display);
    auto *wrapped = static_cast<wl_display *>(wl_proxy_create_wrapper(display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(wrapped), queue);
    wl_registry *registry = wl_display_get_registry(wrapped);
    wl_proxy_wrapper_destroy(wrapped);
    zxdg_importer_v2 *importer = nullptr;
    static const wl_registry_listener listener {
        [](void *data, wl_registry *r, uint32_t name, const char *iface, uint32_t) {
            if (!std::strcmp(iface, zxdg_importer_v2_interface.name))
                *static_cast<zxdg_importer_v2 **>(data) = static_cast<zxdg_importer_v2 *>(wl_registry_bind(r, name, &zxdg_importer_v2_interface, 1));
        },
        [](void *, wl_registry *, uint32_t) {} };
    wl_registry_add_listener(registry, &listener, &importer);
    wl_display_roundtrip_queue(display, queue);
    if (!importer) return;
    // żyje do końca procesu – zniszczenie zerwałoby powiązanie
    zxdg_imported_v2 *parent = zxdg_importer_v2_import_toplevel(importer, handle.mid(8).toUtf8().constData());
    zxdg_imported_v2_set_parent_of(parent, surface);
    wl_display_flush(display);
}
#else
void Foreign::setParent(QWindow *, const QString &) {}
#endif
