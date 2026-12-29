#pragma once
#include <QQuickImageProvider>

// A small raster at the design grid resolution, enlarged with nearest-neighbour
// sampling. Works equally with the software and accelerated Qt renderers.
class PixelArt : public QQuickImageProvider {
public:
    PixelArt() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
