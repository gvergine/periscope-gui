// .pscap capture files: the PWP frames of a session, as received.
//
// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <QByteArray>
#include <QString>

class EventStore;

namespace Capture {

// File layout (PWP_CAPTURE_MAGIC in pwp.h): the 8 bytes "PSCAP1\n\0", then
// HELLO, STRINGS and EVENTS frames exactly as the daemon sent them. A HELLO
// starts a new string-id stream, so captures spanning reconnects or daemons
// load correctly. periscoped -f writes its spool in this format too.
extern const QByteArray kMagic;

// Keep only the frame types a capture needs.
bool wanted(quint8 frameType);

bool save(const QString &file, const QByteArray &frames, QString *error);

// Appends the capture's events to `store`. Returns false with `error` set.
bool load(const QString &file, EventStore *store, QByteArray *framesOut, QString *error);

// Applies one frame (header included) to a store.
void apply(EventStore *store, quint8 type, const QByteArray &frame);

} // namespace Capture
