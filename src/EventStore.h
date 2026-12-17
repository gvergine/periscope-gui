// Columnar store of Periscope events.
//
// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVector>
#include <cstdint>

#include "pwp/pwp.h"

// Holds every event of a session in one array per field, with paths and
// names interned, so millions of events stay compact. String ids received
// from a daemon are remapped to local ids, so sessions from several daemons
// (or reconnects) can share one store.
class EventStore : public QObject
{
    Q_OBJECT
public:
    explicit EventStore(QObject *parent = nullptr);

    int size() const { return int(m_time.size()); }
    void clear();

    // Start mapping a new stream of daemon string ids (on every HELLO).
    void beginStream();

    // Feed one PWP frame payload. Returns the number of events added.
    int addStrings(const uint8_t *p, uint32_t len);
    int addEvents(const uint8_t *p, uint32_t len);

    // Field access by row.
    qint64 timeNs(int i) const { return m_time[i]; }
    qint32 pid(int i) const { return m_pid[i]; }
    qint32 tid(int i) const { return m_tid[i]; }
    qint32 ppid(int i) const { return m_ppid[i]; }   // 0 if unknown
    quint16 call(int i) const { return m_call[i]; }
    qint32 result(int i) const { return m_result[i]; }
    qint32 err(int i) const { return m_err[i]; }
    quint32 flags(int i) const { return m_flags[i]; }
    quint32 mode(int i) const { return m_mode[i]; }
    quint32 pathId(int i) const { return m_path[i]; }
    quint32 nameId(int i) const { return m_name[i]; }
    quint32 errNameId(int i) const { return m_errName[i]; }
    bool failed(int i) const { return m_result[i] < 0; }

    const QString &string(quint32 id) const;
    QString path(int i) const { return string(m_path[i]); }
    QString processName(int i) const { return string(m_name[i]); }
    QString errName(int i) const;

    static QString flagsText(quint32 flags);
    static QString callName(quint16 call);
    QString straceLine(int i) const;

signals:
    void eventsAdded(int first, int count);
    void cleared();

private:
    quint32 intern(const QString &s);
    quint32 mapRemote(quint32 remoteId) const;

    QVector<qint64> m_time;
    QVector<qint32> m_pid, m_tid, m_ppid, m_result, m_err;
    QVector<quint16> m_call;
    QVector<quint32> m_flags, m_mode, m_path, m_name, m_errName;

    QVector<QString> m_strings;            // local id -> string, [0] = ""
    QHash<QString, quint32> m_stringIds;
    QVector<quint32> m_remote;             // daemon id -> local id
};
