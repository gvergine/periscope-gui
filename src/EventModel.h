// Table model over EventStore with fast filtering.
//
// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <QAbstractTableModel>
#include <QRegularExpression>
#include <QVector>

class EventStore;

struct EventFilter {
    QString process;           // substring of the process name, or a PID
    QString path;              // substring, or a regex when pathIsRegex
    bool pathIsRegex = false;
    bool failuresOnly = false;
    quint16 call = 0;          // 0 = any
};

// Rows are an index into the store: filtering rebuilds the index, new events
// are appended to it when they match, and nothing is ever copied.
class EventModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column { ColTime, ColProcess, ColPid, ColTid, ColCall, ColPath, ColFlags, ColResult, ColCount };

    explicit EventModel(EventStore *store, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;

    void setFilter(const EventFilter &f);
    const EventFilter &filter() const { return m_filter; }
    bool filterValid() const { return m_filterValid; }

    // Store row of a model row, or -1.
    int storeRow(int row) const { return row >= 0 && row < m_rows.size() ? m_rows[row] : -1; }
    int visibleFailures() const { return m_failures; }

private:
    bool matches(int i) const;
    void onEventsAdded(int first, int count);
    void rebuild();

    EventStore *m_store;
    EventFilter m_filter;
    QRegularExpression m_pathRe;
    bool m_filterValid = true;
    qint32 m_pidFilter = -1;
    QVector<int> m_rows;
    int m_failures = 0;
};
