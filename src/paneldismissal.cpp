#include "paneldismissal.h"
#include "qwayland-hyprland-focus-grab-v1.h"

#include <QQuickWindow>
#include <QWaylandClientExtensionTemplate>
#include <qpa/qplatformwindow_p.h>

namespace {
class Grab final : public QtWayland::hyprland_focus_grab_v1 {
public:
    explicit Grab(QQuickWindow *panel) : m_panel(panel) {}
    ~Grab() override {
        if (isInitialized())
            destroy();
    }

private:
    void hyprland_focus_grab_v1_cleared() override {
        // Finish dispatching the Wayland event before tearing down the surface.
        QMetaObject::invokeMethod(m_panel, &QWindow::close, Qt::QueuedConnection);
    }
    QQuickWindow *m_panel;
};

class PanelGrab final : public QWaylandClientExtensionTemplate<PanelGrab>,
                        public QtWayland::hyprland_focus_grab_manager_v1 {
public:
    explicit PanelGrab(QQuickWindow *panel)
        : QWaylandClientExtensionTemplate(1, panel), m_grab(panel) {
        initialize();
        auto *native = panel->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
        if (!isActive() || !native || !native->surface())
            return;
        m_grab.init(create_grab());
        m_grab.add_surface(native->surface());
        m_grab.commit();
    }
    ~PanelGrab() override {
        if (isInitialized())
            destroy();
    }

private:
    Grab m_grab;
};
}

void installPanelDismissal(QQuickWindow *window) {
    // Wait for a mapped surface. In particular, the click that launches the
    // panel must finish before we ask Hyprland to watch for an outside press.
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [window] {
        if (!window->isVisible())
            return;
        new PanelGrab(window);
        // On-demand layer surfaces can start unfocused. Only react to a real
        // transition away, and let Qt finish transferring focus to a popup.
        QObject::connect(window, &QWindow::activeChanged, window, [window] {
            if (!window->isActive() && window->isVisible())
                window->close();
        }, Qt::QueuedConnection);
    }, Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
}
