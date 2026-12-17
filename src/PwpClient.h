// PWP client: TCP connection to periscoped, frame parsing, commands.
//
// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QTcpSocket>
#include <functional>

#include "pwp/pwp.h"

// Splits a byte stream into PWP frames. Used for sockets and capture files.
class FrameParser
{
public:
    using Handler = std::function<void(quint8 type, const QByteArray &frame)>;

    // Appends data and calls `handler` with each complete frame (header
    // included). Returns false on a malformed stream.
    bool feed(const QByteArray &data, const Handler &handler);
    void reset() { m_buf.clear(); }

private:
    QByteArray m_buf;
};

class PwpClient : public QObject
{
    Q_OBJECT
public:
    explicit PwpClient(QObject *parent = nullptr);
    ~PwpClient() override;

    void connectTo(const QString &host, quint16 port);
    void disconnectFromDaemon();
    bool isConnected() const;
    QString peer() const { return m_peer; }

    // Sends a COMMAND; the id is filled in and returned.
    int sendCommand(QJsonObject cmd);

    int watchName(const QString &name, bool failuresOnly);
    int watchPid(qint32 pid, bool failuresOnly);
    int unwatchName(const QString &name);
    int unwatchPid(qint32 pid);
    int listProcesses();
    int listWatches();

signals:
    void connected();
    void disconnected(const QString &reason);
    void frameReceived(quint8 type, const QByteArray &frame); // header included
    void hello(const QJsonObject &obj);
    void reply(const QJsonObject &obj);
    void status(const QJsonObject &obj);

private:
    void onReadyRead();

    QTcpSocket m_sock;
    FrameParser m_parser;
    QString m_peer;
    int m_nextId = 1;
};
