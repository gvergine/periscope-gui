// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#include "PwpClient.h"

#include <QJsonDocument>

bool FrameParser::feed(const QByteArray &data, const Handler &handler)
{
    m_buf.append(data);
    int off = 0;
    while (m_buf.size() - off >= PWP_HEADER_SIZE) {
        const auto *h = reinterpret_cast<const uint8_t *>(m_buf.constData() + off);
        uint8_t type;
        uint32_t len;
        if (pwp_parse_header(h, &type, &len) != 0) {
            m_buf.clear();
            return false;
        }
        if (quint64(m_buf.size() - off) < quint64(PWP_HEADER_SIZE) + len)
            break;
        handler(type, m_buf.mid(off, int(PWP_HEADER_SIZE + len)));
        off += int(PWP_HEADER_SIZE + len);
    }
    m_buf.remove(0, off);
    return true;
}

PwpClient::PwpClient(QObject *parent) : QObject(parent)
{
    connect(&m_sock, &QTcpSocket::connected, this, [this] {
        m_sock.setSocketOption(QAbstractSocket::LowDelayOption, 1);
        QJsonObject h{{"proto", PWP_VERSION}, {"client", "periscope-gui"}};
        QByteArray json = QJsonDocument(h).toJson(QJsonDocument::Compact);
        QByteArray frame(PWP_HEADER_SIZE, '\0');
        pwp_put_header(reinterpret_cast<uint8_t *>(frame.data()), PWP_HELLO, uint32_t(json.size()));
        m_sock.write(frame + json);
        emit connected();
    });
    connect(&m_sock, &QTcpSocket::disconnected, this, [this] {
        emit disconnected(tr("connection closed"));
    });
    connect(&m_sock, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (m_sock.state() != QAbstractSocket::ConnectedState)
            emit disconnected(m_sock.errorString());
    });
    connect(&m_sock, &QTcpSocket::readyRead, this, &PwpClient::onReadyRead);
}

PwpClient::~PwpClient()
{
    // The socket emits disconnected() while it is destroyed; by then this
    // object is half gone, so stop listening first.
    m_sock.disconnect(this);
}

void PwpClient::connectTo(const QString &host, quint16 port)
{
    m_sock.abort();
    m_parser.reset();
    m_peer = QStringLiteral("%1:%2").arg(host).arg(port);
    m_sock.connectToHost(host, port);
}

void PwpClient::disconnectFromDaemon()
{
    m_sock.disconnectFromHost();
}

bool PwpClient::isConnected() const
{
    return m_sock.state() == QAbstractSocket::ConnectedState;
}

void PwpClient::onReadyRead()
{
    const bool ok = m_parser.feed(m_sock.readAll(), [this](quint8 type, const QByteArray &frame) {
        emit frameReceived(type, frame);
        if (type == PWP_HELLO || type == PWP_REPLY || type == PWP_STATUS) {
            const QJsonObject obj = QJsonDocument::fromJson(frame.mid(PWP_HEADER_SIZE)).object();
            if (type == PWP_HELLO) emit hello(obj);
            else if (type == PWP_REPLY) emit reply(obj);
            else emit status(obj);
        }
    });
    if (!ok) {
        m_sock.abort();
        emit disconnected(tr("protocol error"));
    }
}

int PwpClient::sendCommand(QJsonObject cmd)
{
    if (!isConnected())
        return 0;
    const int id = m_nextId++;
    cmd.insert(QStringLiteral("id"), id);
    const QByteArray json = QJsonDocument(cmd).toJson(QJsonDocument::Compact);
    QByteArray frame(PWP_HEADER_SIZE, '\0');
    pwp_put_header(reinterpret_cast<uint8_t *>(frame.data()), PWP_COMMAND, uint32_t(json.size()));
    m_sock.write(frame + json);
    return id;
}

int PwpClient::watchName(const QString &name, bool failuresOnly)
{
    return sendCommand({{"cmd", "watch"}, {"match", "name"}, {"value", name},
                        {"failures_only", failuresOnly}});
}

int PwpClient::watchPid(qint32 pid, bool failuresOnly)
{
    return sendCommand({{"cmd", "watch"}, {"match", "pid"}, {"value", pid},
                        {"failures_only", failuresOnly}});
}

int PwpClient::unwatchName(const QString &name)
{
    return sendCommand({{"cmd", "unwatch"}, {"match", "name"}, {"value", name}});
}

int PwpClient::unwatchPid(qint32 pid)
{
    return sendCommand({{"cmd", "unwatch"}, {"match", "pid"}, {"value", pid}});
}

int PwpClient::listProcesses()
{
    return sendCommand({{"cmd", "list_processes"}});
}

int PwpClient::listWatches()
{
    return sendCommand({{"cmd", "list_watches"}});
}
