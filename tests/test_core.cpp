// Tests for the GUI core: frame parsing, event store, filtering, captures.
//
// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "Capture.h"
#include "EventModel.h"
#include "EventStore.h"
#include "PwpClient.h"

namespace {

QByteArray frame(quint8 type, const QByteArray &payload)
{
    QByteArray f(PWP_HEADER_SIZE, '\0');
    pwp_put_header(reinterpret_cast<uint8_t *>(f.data()), type, uint32_t(payload.size()));
    return f + payload;
}

QByteArray stringsFrame(const QList<QPair<quint32, QByteArray>> &entries)
{
    QByteArray p(4, '\0');
    pwp_put_u32(reinterpret_cast<uint8_t *>(p.data()), uint32_t(entries.size()));
    for (const auto &e : entries) {
        QByteArray h(6, '\0');
        pwp_put_u32(reinterpret_cast<uint8_t *>(h.data()), e.first);
        pwp_put_u16(reinterpret_cast<uint8_t *>(h.data()) + 4, uint16_t(e.second.size()));
        p += h + e.second;
    }
    return frame(PWP_STRINGS, p);
}

// Record size 56 on purpose: readers must skip bytes they do not know.
QByteArray eventsFrame(const QList<pwp_event> &events, uint16_t rsize = 56)
{
    QByteArray p(PWP_EVENTS_HEADER, '\0');
    auto *h = reinterpret_cast<uint8_t *>(p.data());
    pwp_put_u32(h, uint32_t(events.size()));
    pwp_put_u16(h + 4, rsize);
    pwp_put_u16(h + 6, PWP_EVENT_VERSION);
    for (const auto &e : events) {
        // Encode the current version, then cut or pad to rsize (a v1 record
        // is shorter, a future one longer).
        QByteArray r(qMax<int>(rsize, PWP_EVENT_SIZE), '\x7f');
        pwp_put_event(reinterpret_cast<uint8_t *>(r.data()), &e);
        r.truncate(rsize);
        p += r;
    }
    return frame(PWP_EVENTS, p);
}

pwp_event ev(qint32 pid, quint16 call, qint32 result, quint32 path, quint32 name,
             quint32 errName = 0, qint32 err = 0, quint32 flags = PWP_O_RDONLY)
{
    pwp_event e{};
    e.t_ns = 1765300000123456789ll;
    e.pid = pid;
    e.tid = 1;
    e.type = PWP_EV_OPEN;
    e.call = call;
    e.result = result;
    e.err = err;
    e.flags = flags;
    e.path_id = path;
    e.name_id = name;
    e.err_name_id = errName;
    return e;
}

// A small session: strings 1..4, five events.
QByteArray session()
{
    QByteArray s = frame(PWP_HELLO, R"({"proto":1})");
    s += stringsFrame({{1, "/etc/app.conf"}, {2, "myservice"}, {3, "EACCES"}, {4, "/tmp/x"}});
    s += eventsFrame({
        ev(100, PWP_CALL_OPEN, 3, 1, 2),
        ev(100, PWP_CALL_OPEN, -1, 1, 2, 3, 13),
        ev(100, PWP_CALL_FOPEN, -1, 4, 2, 0, 2),
        ev(200, PWP_CALL_OPENAT, 4, 4, 2, 0, 0, PWP_O_RDWR | PWP_O_CREAT | PWP_O_CLOEXEC),
        ev(300, PWP_CALL_OPENDIR, 0, 4, 2),
    });
    return s;
}

void feed(EventStore *store, const QByteArray &bytes, int chunk)
{
    FrameParser parser;
    for (int off = 0; off < bytes.size(); off += chunk)
        QVERIFY(parser.feed(bytes.mid(off, chunk), [&](quint8 t, const QByteArray &f) {
            Capture::apply(store, t, f);
        }));
}

} // namespace

class TestCore : public QObject
{
    Q_OBJECT
private slots:
    void parsesInAnyChunkSize()
    {
        for (int chunk : {1, 3, 7, 64, 100000}) {
            EventStore store;
            feed(&store, session(), chunk);
            QCOMPARE(store.size(), 5);
            QCOMPARE(store.path(0), QStringLiteral("/etc/app.conf"));
            QCOMPARE(store.processName(3), QStringLiteral("myservice"));
            QCOMPARE(store.errName(1), QStringLiteral("EACCES"));
            QCOMPARE(store.errName(2), QStringLiteral("errno 2"));
            QVERIFY(store.errName(0).isEmpty());
        }
    }

    void rejectsGarbage()
    {
        FrameParser parser;
        QVERIFY(!parser.feed(QByteArray("XXXXXXXXXXXX"), [](quint8, const QByteArray &) {}));
    }

    void remapsIdsAcrossStreams()
    {
        EventStore store;
        feed(&store, session(), 1000);
        // A second daemon reuses id 1 for a different path.
        QByteArray second = frame(PWP_HELLO, "{}");
        second += stringsFrame({{1, "/other/path"}, {2, "other"}});
        second += eventsFrame({ev(9, PWP_CALL_OPEN, 3, 1, 2)});
        feed(&store, second, 1000);
        QCOMPARE(store.size(), 6);
        QCOMPARE(store.path(0), QStringLiteral("/etc/app.conf"));
        QCOMPARE(store.path(5), QStringLiteral("/other/path"));
        QCOMPARE(store.processName(5), QStringLiteral("other"));
    }

    void parentPidByRecordVersion()
    {
        pwp_event e = ev(100, PWP_CALL_OPEN, 3, 1, 2);
        e.ppid = 77;
        EventStore store;
        QByteArray s = frame(PWP_HELLO, "{}") + stringsFrame({{1, "/a"}, {2, "app"}});
        s += eventsFrame({e}, PWP_EVENT_V2_SIZE);
        s += eventsFrame({e}, PWP_EVENT_V1_SIZE);   // an older daemon
        feed(&store, s, 1000);
        QCOMPARE(store.size(), 2);
        QCOMPARE(store.ppid(0), 77);
        QCOMPARE(store.ppid(1), 0);
        QCOMPARE(store.path(1), QStringLiteral("/a"));
    }

    void formatsFlagsAndLines()
    {
        QCOMPARE(EventStore::flagsText(PWP_O_RDWR | PWP_O_CREAT | PWP_O_CLOEXEC),
                 QStringLiteral("O_RDWR|O_CREAT|O_CLOEXEC"));
        EventStore store;
        feed(&store, session(), 1000);
        const QString line = store.straceLine(1);
        QVERIFY2(line.contains(QStringLiteral("myservice[100/1] open(\"/etc/app.conf\", O_RDONLY) = -1 EACCES (13)")),
                 qPrintable(line));
    }

    void filters()
    {
        EventStore store;
        EventModel model(&store);
        feed(&store, session(), 1000);
        QCOMPARE(model.rowCount(), 5);
        QCOMPARE(model.visibleFailures(), 2);

        EventFilter f;
        f.failuresOnly = true;
        model.setFilter(f);
        QCOMPARE(model.rowCount(), 2);

        f = {};
        f.process = QStringLiteral("200");
        model.setFilter(f);
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.storeRow(0), 3);

        f = {};
        f.path = QStringLiteral("^/tmp/");
        f.pathIsRegex = true;
        model.setFilter(f);
        QCOMPARE(model.rowCount(), 3);

        f.path = QStringLiteral("([");
        model.setFilter(f);
        QVERIFY(!model.filterValid());
        QCOMPARE(model.rowCount(), 0);

        f = {};
        f.call = PWP_CALL_OPENDIR;
        model.setFilter(f);
        QCOMPARE(model.rowCount(), 1);

        // Live events are appended only when they match.
        f = {};
        f.failuresOnly = true;
        model.setFilter(f);
        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        feed(&store, eventsFrame({ev(1, PWP_CALL_OPEN, 5, 1, 2), ev(1, PWP_CALL_OPEN, -1, 1, 2, 3, 13)}), 1000);
        QCOMPARE(inserted.count(), 1);
        QCOMPARE(model.rowCount(), 3);
    }

    void captureRoundTrip()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("s.pscap"));
        QString err;
        QVERIFY(Capture::save(file, session(), &err));

        EventStore store;
        QByteArray frames;
        QVERIFY2(Capture::load(file, &store, &frames, &err), qPrintable(err));
        QCOMPARE(store.size(), 5);
        QCOMPARE(frames, session());

        QFile bad(dir.filePath(QStringLiteral("bad.pscap")));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("not a capture");
        bad.close();
        QVERIFY(!Capture::load(bad.fileName(), &store, nullptr, &err));
    }
};

QTEST_MAIN(TestCore)
#include "test_core.moc"
