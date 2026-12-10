// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#include "Capture.h"

#include <QFile>
#include <QObject>
#include <QSaveFile>

#include "EventStore.h"
#include "PwpClient.h"

namespace Capture {

const QByteArray kMagic(PWP_CAPTURE_MAGIC, PWP_CAPTURE_MAGIC_LEN);

bool wanted(quint8 type)
{
    return type == PWP_HELLO || type == PWP_STRINGS || type == PWP_EVENTS;
}

void apply(EventStore *store, quint8 type, const QByteArray &frame)
{
    const auto *p = reinterpret_cast<const uint8_t *>(frame.constData()) + PWP_HEADER_SIZE;
    const auto len = uint32_t(frame.size() - PWP_HEADER_SIZE);
    switch (type) {
    case PWP_HELLO:   store->beginStream(); break;
    case PWP_STRINGS: store->addStrings(p, len); break;
    case PWP_EVENTS:  store->addEvents(p, len); break;
    default: break;
    }
}

bool save(const QString &file, const QByteArray &frames, QString *error)
{
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(kMagic) != kMagic.size() ||
        f.write(frames) != frames.size() || !f.commit()) {
        *error = f.errorString();
        return false;
    }
    return true;
}

bool load(const QString &file, EventStore *store, QByteArray *framesOut, QString *error)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = f.errorString();
        return false;
    }
    if (f.read(kMagic.size()) != kMagic) {
        *error = QObject::tr("not a Periscope capture");
        return false;
    }
    FrameParser parser;
    bool ok = true;
    while (ok && !f.atEnd()) {
        ok = parser.feed(f.read(1 << 20), [&](quint8 type, const QByteArray &frame) {
            if (!wanted(type))
                return;
            apply(store, type, frame);
            if (framesOut)
                framesOut->append(frame);
        });
    }
    if (!ok)
        *error = QObject::tr("the capture is damaged");
    return ok;
}

} // namespace Capture
