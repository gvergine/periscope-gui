// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#include "EventStore.h"

#include <QDateTime>

EventStore::EventStore(QObject *parent) : QObject(parent)
{
    m_strings.append(QString());
}

void EventStore::clear()
{
    m_time.clear(); m_pid.clear(); m_tid.clear(); m_ppid.clear(); m_result.clear(); m_err.clear();
    m_call.clear(); m_flags.clear(); m_mode.clear(); m_path.clear(); m_name.clear();
    m_errName.clear();
    // Strings stay: the current stream's ids keep pointing at them.
    emit cleared();
}

void EventStore::beginStream()
{
    m_remote.clear();
}

quint32 EventStore::intern(const QString &s)
{
    auto it = m_stringIds.constFind(s);
    if (it != m_stringIds.constEnd())
        return it.value();
    quint32 id = quint32(m_strings.size());
    m_strings.append(s);
    m_stringIds.insert(s, id);
    return id;
}

quint32 EventStore::mapRemote(quint32 remoteId) const
{
    return remoteId < quint32(m_remote.size()) ? m_remote[int(remoteId)] : 0;
}

const QString &EventStore::string(quint32 id) const
{
    return id < quint32(m_strings.size()) ? m_strings[int(id)] : m_strings[0];
}

QString EventStore::errName(int i) const
{
    if (m_result[i] >= 0)
        return QString();
    const QString &n = string(m_errName[i]);
    return n.isEmpty() ? QStringLiteral("errno %1").arg(m_err[i]) : n;
}

int EventStore::addStrings(const uint8_t *p, uint32_t len)
{
    if (len < 4)
        return 0;
    uint32_t count = pwp_get_u32(p), off = 4;
    for (uint32_t i = 0; i < count && off + 6 <= len; i++) {
        uint32_t id = pwp_get_u32(p + off);
        uint16_t sl = pwp_get_u16(p + off + 4);
        off += 6;
        if (off + sl > len || id == 0 || id > 50000000u)
            break;
        if (id >= quint32(m_remote.size()))
            m_remote.resize(int(id) + 1);
        m_remote[int(id)] = intern(QString::fromUtf8(reinterpret_cast<const char *>(p + off), sl));
        off += sl;
    }
    return 0;
}

int EventStore::addEvents(const uint8_t *p, uint32_t len)
{
    if (len < PWP_EVENTS_HEADER)
        return 0;
    const uint32_t count = pwp_get_u32(p);
    const uint16_t rsize = pwp_get_u16(p + 4);
    if (rsize < PWP_EVENT_V1_SIZE)
        return 0;
    const int first = size();
    int added = 0;
    for (uint32_t i = 0; i < count; i++) {
        size_t off = PWP_EVENTS_HEADER + size_t(i) * rsize;
        if (off + rsize > len)
            break;
        pwp_event e;
        pwp_get_event(p + off, rsize, &e);
        if (e.type != PWP_EV_OPEN)
            continue;
        m_time.append(e.t_ns);
        m_pid.append(e.pid);
        m_tid.append(e.tid);
        m_ppid.append(e.ppid);
        m_call.append(e.call);
        m_result.append(e.result);
        m_err.append(e.err);
        m_flags.append(e.flags);
        m_mode.append(e.mode);
        m_path.append(mapRemote(e.path_id));
        m_name.append(mapRemote(e.name_id));
        m_errName.append(mapRemote(e.err_name_id));
        added++;
    }
    if (added)
        emit eventsAdded(first, added);
    return added;
}

QString EventStore::flagsText(quint32 f)
{
    QStringList parts;
    switch (f & PWP_O_ACCMODE) {
    case PWP_O_WRONLY: parts << QStringLiteral("O_WRONLY"); break;
    case PWP_O_RDWR:   parts << QStringLiteral("O_RDWR"); break;
    default:           parts << QStringLiteral("O_RDONLY"); break;
    }
    static const struct { quint32 bit; const char *name; } names[] = {
        { PWP_O_CREAT, "O_CREAT" }, { PWP_O_EXCL, "O_EXCL" }, { PWP_O_TRUNC, "O_TRUNC" },
        { PWP_O_APPEND, "O_APPEND" }, { PWP_O_NONBLOCK, "O_NONBLOCK" },
        { PWP_O_DIRECTORY, "O_DIRECTORY" }, { PWP_O_CLOEXEC, "O_CLOEXEC" },
        { PWP_O_NOFOLLOW, "O_NOFOLLOW" }, { PWP_O_SYNC, "O_SYNC" },
    };
    for (const auto &n : names)
        if (f & n.bit)
            parts << QLatin1String(n.name);
    return parts.join(QLatin1Char('|'));
}

QString EventStore::callName(quint16 call)
{
    if (call == 0 || call > PWP_CALL_LAST)
        return QString::number(call); // from a newer daemon
    return QLatin1String(pwp_call_name(call));
}

QString EventStore::straceLine(int i) const
{
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(m_time[i] / 1000000);
    QString line = QStringLiteral("%1.%2 %3[%4/%5] %6(\"%7\", %8) = %9")
        .arg(t.toString(QStringLiteral("HH:mm:ss")))
        .arg(qint64((m_time[i] % 1000000000) / 1000), 6, 10, QLatin1Char('0'))
        .arg(processName(i)).arg(m_pid[i]).arg(m_tid[i])
        .arg(callName(m_call[i]), path(i), flagsText(m_flags[i]))
        .arg(m_result[i]);
    if (m_result[i] < 0)
        line += QStringLiteral(" %1 (%2)").arg(errName(i)).arg(m_err[i]);
    return line;
}
