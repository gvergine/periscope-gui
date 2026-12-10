// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#include "EventModel.h"

#include <QBrush>
#include <QColor>
#include <QDateTime>
#include <QFont>

#include "EventStore.h"

namespace {
// Brand amber for failures; a stronger tint for permission errors (secpol).
const QColor kFailTint(245, 158, 11, 40);
const QColor kDeniedTint(245, 158, 11, 110);
}

EventModel::EventModel(EventStore *store, QObject *parent)
    : QAbstractTableModel(parent), m_store(store)
{
    connect(store, &EventStore::eventsAdded, this, &EventModel::onEventsAdded);
    connect(store, &EventStore::cleared, this, &EventModel::rebuild);
}

int EventModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int EventModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant EventModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case ColTime:    return tr("Time");
    case ColProcess: return tr("Process");
    case ColPid:     return tr("PID");
    case ColTid:     return tr("TID");
    case ColCall:    return tr("Call");
    case ColPath:    return tr("Path");
    case ColFlags:   return tr("Flags");
    case ColResult:  return tr("Result");
    }
    return {};
}

QVariant EventModel::data(const QModelIndex &index, int role) const
{
    const int i = storeRow(index.row());
    if (i < 0)
        return {};
    const EventStore &s = *m_store;

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColTime: {
            const QDateTime t = QDateTime::fromMSecsSinceEpoch(s.timeNs(i) / 1000000);
            return QStringLiteral("%1.%2")
                .arg(t.toString(QStringLiteral("HH:mm:ss")))
                .arg(qint64((s.timeNs(i) % 1000000000) / 1000), 6, 10, QLatin1Char('0'));
        }
        case ColProcess: return s.processName(i);
        case ColPid:     return s.pid(i);
        case ColTid:     return s.tid(i);
        case ColCall:    return EventStore::callName(s.call(i));
        case ColPath:    return s.path(i);
        case ColFlags:   return EventStore::flagsText(s.flags(i));
        case ColResult:
            return s.failed(i) ? s.errName(i) : QString::number(s.result(i));
        }
    } else if (role == Qt::BackgroundRole && s.failed(i)) {
        const QString e = s.errName(i);
        const bool denied = e == QLatin1String("EACCES") || e == QLatin1String("EPERM");
        return QBrush(denied ? kDeniedTint : kFailTint);
    } else if (role == Qt::FontRole && s.failed(i) && index.column() == ColResult) {
        QFont f;
        f.setBold(true);
        return f;
    } else if (role == Qt::ToolTipRole && index.column() == ColPath) {
        return s.path(i);
    } else if (role == Qt::ToolTipRole && index.column() == ColPid && s.ppid(i)) {
        return tr("Parent PID %1").arg(s.ppid(i));
    } else if (role == Qt::TextAlignmentRole &&
               (index.column() == ColPid || index.column() == ColTid)) {
        return int(Qt::AlignRight | Qt::AlignVCenter);
    }
    return {};
}

void EventModel::setFilter(const EventFilter &f)
{
    m_filter = f;
    bool ok = false;
    const qint32 pid = f.process.trimmed().toInt(&ok);
    m_pidFilter = ok ? pid : -1;
    m_filterValid = true;
    if (f.pathIsRegex && !f.path.isEmpty()) {
        m_pathRe = QRegularExpression(f.path);
        m_filterValid = m_pathRe.isValid();
    }
    rebuild();
}

bool EventModel::matches(int i) const
{
    const EventStore &s = *m_store;
    if (m_filter.failuresOnly && !s.failed(i))
        return false;
    if (m_filter.call && s.call(i) != m_filter.call)
        return false;
    if (!m_filter.process.isEmpty()) {
        if (m_pidFilter >= 0) {
            if (s.pid(i) != m_pidFilter)
                return false;
        } else if (!s.processName(i).contains(m_filter.process, Qt::CaseInsensitive)) {
            return false;
        }
    }
    if (!m_filter.path.isEmpty()) {
        if (m_filter.pathIsRegex) {
            if (!m_filterValid || !m_pathRe.match(s.path(i)).hasMatch())
                return false;
        } else if (!s.path(i).contains(m_filter.path, Qt::CaseInsensitive)) {
            return false;
        }
    }
    return true;
}

void EventModel::rebuild()
{
    beginResetModel();
    m_rows.clear();
    m_failures = 0;
    const int n = m_store->size();
    for (int i = 0; i < n; i++)
        if (matches(i)) {
            m_rows.append(i);
            if (m_store->failed(i))
                m_failures++;
        }
    endResetModel();
}

void EventModel::onEventsAdded(int first, int count)
{
    QVector<int> add;
    for (int i = first; i < first + count; i++)
        if (matches(i))
            add.append(i);
    if (add.isEmpty())
        return;
    beginInsertRows({}, m_rows.size(), m_rows.size() + add.size() - 1);
    for (int i : add) {
        m_rows.append(i);
        if (m_store->failed(i))
            m_failures++;
    }
    endInsertRows();
}
