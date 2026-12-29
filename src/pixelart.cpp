#include "pixelart.h"

#include <QColor>
#include <QHash>
#include <QImage>
#include <algorithm>
#include <cmath>

namespace {
// An ordered threshold matrix produces the same transitions from isolated
// dots to checkers to solid ink as the desktop's sphere.
constexpr int bayer[8][8] = {
    { 0,32, 8,40, 2,34,10,42}, {48,16,56,24,50,18,58,26},
    {12,44, 4,36,14,46, 6,38}, {60,28,52,20,62,30,54,22},
    { 3,35,11,43, 1,33, 9,41}, {51,19,59,27,49,17,57,25},
    {15,47, 7,39,13,45, 5,37}, {63,31,55,23,61,29,53,21}
};
bool dot(int x, int y, double fraction) {
    return bayer[y & 7][x & 7] + .5 < fraction * 64;
}

bool globe(int x, int y, double cx, double cy, double radius, bool striped = false) {
    const auto u = (x - cx) / radius, v = (y - cy) / radius, r2 = u * u + v * v;
    if (r2 > 1)
        return false;
    const double light = std::max(0., .56 * std::sqrt(1 - r2) - .44 * u - .69 * v);
    return dot(x, y, std::pow(light, 1.32) * (striped && y % 5 == 0 ? .22 : 1));
}

void history(QImage &image, const QString &data, QRgb ink, QRgb line, bool segmented) {
    const int w = image.width(), h = image.height();
    QList<int> samples;
    for (const auto &part : data.split(',', Qt::SkipEmptyParts)) {
        const int v = part.toInt();
        samples << (v < 0 ? -1 : qBound(0, v, 100));
    }
    const int n = samples.size();
    // Expand the time axis as samples arrive, up to a minute. Leave gaps
    // for missing data, including the first rate sample after startup.
    const int span = qMax(n, 5);
    int previous = -1;
    for (int x = 0; x < w; ++x) {
        const int column = segmented ? qMin(w - 1, x / 4 * 4 + 3) : x;
        const double t = double(column) / (w - 1) * (span - 1) - (span - n);
        const int i = qFloor(t), j = qMin(i + 1, n - 1);
        int top = -1;
        if (i >= 0 && i < n && samples[i] >= 0 && (t == i || samples[j] >= 0)) {
            const double value = samples[i] + (samples[j] - samples[i]) * (t - i);
            top = h - 2 - qRound(value * (h - 4) / 100.);
        }
        for (int y = 0; y < h; ++y) {
            if ((y == h / 4 || y == h / 2 || y == 3 * h / 4) && x % 3 == 0)
                image.setPixel(x, y, line);
            if (top < 0)
                continue;
            const double density = 1. - (y - top) / double(h - top);
            if (segmented) {
                if ((x % 4 != 3 || x == w - 1) && y >= top && (y == top || (y % 3 != 2 && dot(x, y, .43 + density * .6))))
                    image.setPixel(x, y, ink);
            } else if ((previous >= 0 && y >= std::min(previous, top) && y <= std::max(previous, top))
                       || y == top || (y > top && dot(x, y, .67 * density * density))) {
                image.setPixel(x, y, ink);
            }
        }
        previous = top;
    }
}

const QHash<QString, QByteArray> glyphs{
    {"cpu", "247e42dbdb427e24"}, {"gpu", "00ff8199a599ff24"}, {"ram", "00ff81abab81ff52"},
    {"net", "10385410082a1c08"}, {"temp", "18242434345a423c"}, {"disk", "3c424281ff85ff00"},
    {"pause","0066666666666600"}, {"play","4060707878706040"}, {"pulse","00202252d7080800"},
    {"chevron","0000814224180000"}, {"arrow","000804fe04080000"}, {"check","0001020488502000"},
    {"warn","181824245a4299ff"}, {"paint","3c42a581a7442418"}, {"close","0042241818244200"},
    {"fan","1c9cdaa55b390000"}, {"settings","185aff663cff5a18"}, {"plus","0010107c10100000"},
    {"minus","0000007c00000000"}, {"info","1800181818181800"}, {"clock","3c4291918d81423c"}
};
}

QImage PixelArt::requestImage(const QString &id, QSize *size, const QSize &requested) {
    const auto fields = id.split('/');
    const auto kind = fields.value(0);
    const int layout = fields.value(1).toInt();
    const auto ink = QColor("#" + fields.value(2)).rgba();
    const auto track = QColor("#" + fields.value(3)).rgba();
    const double fill = qBound(-1., fields.value(4).toDouble() / 100., 1.);
    const auto bitmap = glyphs.value(kind);
    int w = qBound(8, requested.width(), 2048), h = qBound(6, requested.height(), 512);
    if (!bitmap.isEmpty())
        w = h = 8;
    QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (size)
        *size = image.size();
    if (!bitmap.isEmpty()) {
        const auto rows = QByteArray::fromHex(bitmap);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                if (rows.at(y) & (128 >> x))
                    image.setPixel(x, y, ink);
    } else if (kind == "plot") {
        history(image, fields.value(5), ink, track, layout == 2);
    } else if (kind == "meter") {
        const int pitch = layout == 2 ? 5 : 8;
        for (int x = 0; x < w; ++x) {
            if (x % pitch == pitch - 1)
                continue;
            for (int y = 0; y < h; ++y) {
                if (x < w * fill) {
                    if (dot(x, y, 1.27 - x * .48 / w - y * .31 / h))
                        image.setPixel(x, y, ink);
                } else if (dot(x, y, .65)) {
                    image.setPixel(x, y, track);
                }
            }
        }
    } else if (kind == "gauge") {
        constexpr double tau = 6.283185307179586;
        const double cx = (w - 1) / 2., cy = (h - 1) / 2., r = qMin(w, h) / 2.;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double u = x - cx, v = y - cy, d = std::hypot(u, v);
                if (d > r * .79 && d <= r - .3) {
                    const auto pos = std::fmod(std::atan2(u, -v) + tau, tau) / tau;
                    if (pos < fill || dot(x, y, .42))
                        image.setPixel(x, y, pos < fill ? ink : track);
                } else if (globe(x, y, cx, cy, r * .68)) {
                    image.setPixel(x, y, ink);
                }
            }
    } else if (kind == "sphere") {
        const bool orbit = layout == 1;
        const double radius = h * (orbit ? .50 : .80);
        const double cx = w * .5, cy = h * (orbit ? .55 : .9);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double a = (x - cx) / radius, b = (y - cy) / radius + a * .2;
                const double ring = .24 * a * a + 7.8 * b * b;
                if (globe(x, y, cx, cy, radius, layout == 2)
                    || (orbit && ring > .84 && ring < 1.1 && (b > 0 || std::abs(a) > .98) && dot(x,y,.72)))
                    image.setPixel(x, y, ink);
            }
    } else if (kind == "edge") {
        for (int x = 0; x < w; ++x) {
            const double amplitude = .22 + .65 * std::pow(std::sin(3.8 * x / w + .26), 2);
            for (int y = 0; y < h; ++y)
                if (dot(x, y, amplitude * std::pow(double(y + 1) / h, 2.7)))
                    image.setPixel(x, y, ink);
        }
    } else if (kind == "layout") {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int d = std::abs(x - w / 2);
                if ((layout == 0 && (y == 2 || y == h - 2 || (x > 2 && x < 9 && y == h - 3)))
                    || (layout == 1 && std::hypot(double(qMin(d, std::abs(d - 10))), y - h / 2.) < 3.7)
                    || (layout == 2 && (d < 7 - y / 3 || (d > 8 && y % 2 && y > 1))))
                    image.setPixel(x, y, ink);
            }
    }
    return image;
}
