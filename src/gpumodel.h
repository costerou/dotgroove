#pragma once

#include <QDir>
#include <QFile>

// Both DRM and hwmon link to the same PCI device. Use its marketing name
// where available and libdrm's local device/revision table on AMD hardware.
inline QString gpuModel(const QString &devicePath, const QString &root = {}) {
    const QDir device(devicePath);
    auto read = [&](const QString &key) {
        QFile file(device.filePath(key));
        return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray{};
    };
    const QByteArray product = read("product_name");
    if (!product.isEmpty())
        return QString::fromUtf8(product);
    const QByteArray vendor = read("vendor");
    if (vendor == "0x1002") {
        const QByteArray id = read("device").mid(2);
        const QByteArray revision = read("revision").mid(2);
        QFile table(root + "/usr/share/libdrm/amdgpu.ids");
        if (!id.isEmpty() && !revision.isEmpty() && table.open(QIODevice::ReadOnly)) {
            while (!table.atEnd()) {
                const auto fields = table.readLine().split(',');
                if (fields.size() == 3 && fields[0].trimmed().compare(id, Qt::CaseInsensitive) == 0 &&
                    fields[1].trimmed().compare(revision, Qt::CaseInsensitive) == 0)
                    return QString::fromUtf8(fields[2].trimmed());
            }
        }
        return "AMD Radeon";
    }
    if (vendor == "0x10de")
        return "NVIDIA";
    if (vendor == "0x8086")
        return "Intel";
    return {};
}
