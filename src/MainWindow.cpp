// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDockWidget>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTableView>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

#include "Capture.h"
#include "EventModel.h"
#include "EventStore.h"
#include "PwpClient.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_store(new EventStore(this)),
      m_model(new EventModel(m_store, this)),
      m_client(new PwpClient(this))
{
    buildUi();

    connect(m_client, &PwpClient::connected, this, &MainWindow::onConnected);
    connect(m_client, &PwpClient::disconnected, this, &MainWindow::onDisconnected);
    connect(m_client, &PwpClient::hello, this, &MainWindow::onHello);
    connect(m_client, &PwpClient::reply, this, &MainWindow::onReply);
    connect(m_client, &PwpClient::status, this, &MainWindow::onStatus);
    connect(m_client, &PwpClient::frameReceived, this, [this](quint8 type, const QByteArray &frame) {
        if (!Capture::wanted(type))
            return;
        Capture::apply(m_store, type, frame);
        m_frames.append(frame);
        if (type == PWP_EVENTS)
            m_unsaved = true;
    });
    connect(m_model, &QAbstractItemModel::rowsInserted, this, [this] {
        if (m_follow->isChecked())
            m_table->scrollToBottom();
    });

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateStatusBar);
    timer->start(500);
    m_rateClock.start();

    QSettings s;
    restoreGeometry(s.value("window/geometry").toByteArray());
    restoreState(s.value("window/state").toByteArray());
    setConnectedUi(false);
    updateStatusBar();
}

MainWindow::~MainWindow()
{
    // m_client is a child and outlives this destructor's body: no more
    // signals into a half-destroyed window.
    m_client->disconnect(this);
}

// ------------------------------------------------------------------ layout

void MainWindow::buildUi()
{
    setWindowTitle(tr("Periscope"));
    resize(1280, 800);

    // Toolbar: connection
    QSettings s;
    auto *tb = addToolBar(tr("Connection"));
    tb->setObjectName("connectionToolbar");
    tb->setMovable(false);
    tb->addWidget(new QLabel(tr(" Target ")));
    m_host = new QLineEdit(s.value("target/host", "127.0.0.1").toString());
    m_host->setPlaceholderText(tr("host or IP"));
    m_host->setFixedWidth(220);
    m_host->setAccessibleName(tr("Target host"));
    tb->addWidget(m_host);
    tb->addWidget(new QLabel(tr(" Port ")));
    m_port = new QSpinBox;
    m_port->setRange(1, 65535);
    m_port->setValue(s.value("target/port", PWP_DEFAULT_PORT).toInt());
    m_port->setAccessibleName(tr("Target port"));
    tb->addWidget(m_port);
    m_connectAct = tb->addAction(tr("Connect"), this, &MainWindow::toggleConnection);
    auto *spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    connect(m_host, &QLineEdit::returnPressed, this, &MainWindow::toggleConnection);

    // Menus
    auto *file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&Open capture…"), QKeySequence::Open, this, &MainWindow::openCaptureDialog);
    file->addAction(tr("&Save capture…"), QKeySequence::Save, this, &MainWindow::saveCapture);
    file->addAction(tr("&Export as text…"), this, &MainWindow::exportText);
    file->addSeparator();
    file->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);
    auto *view = menuBar()->addMenu(tr("&Events"));
    view->addAction(tr("&Clear"), this, &MainWindow::clearEvents);
    auto *help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("&About Periscope"), this, &MainWindow::showAbout);

    // Target panel (dock)
    auto *dock = new QDockWidget(tr("Target"), this);
    dock->setObjectName("targetDock");
    dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    dock->setWidget(buildTargetPanel());
    addDockWidget(Qt::LeftDockWidgetArea, dock);

    // Events: filter bar, table, detail
    m_table = new QTableView;
    m_table->setModel(m_model);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(m_table->fontMetrics().height() + 6);
    m_table->setAlternatingRowColors(false);
    m_table->setWordWrap(false);
    m_table->setTextElideMode(Qt::ElideMiddle);
    auto *hh = m_table->horizontalHeader();
    hh->setStretchLastSection(false);
    hh->resizeSection(EventModel::ColTime, 120);
    hh->resizeSection(EventModel::ColProcess, 140);
    hh->resizeSection(EventModel::ColPid, 70);
    hh->resizeSection(EventModel::ColTid, 50);
    hh->resizeSection(EventModel::ColCall, 70);
    hh->setSectionResizeMode(EventModel::ColPath, QHeaderView::Stretch);
    hh->resizeSection(EventModel::ColFlags, 200);
    hh->resizeSection(EventModel::ColResult, 90);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged,
            this, &MainWindow::showDetail);

    m_detail = new QTextBrowser;
    m_detail->setPlaceholderText(tr("Select an event to see all its fields."));

    auto *split = new QSplitter(Qt::Vertical);
    split->addWidget(m_table);
    split->addWidget(m_detail);
    split->setStretchFactor(0, 4);
    split->setStretchFactor(1, 1);

    auto *central = new QWidget;
    auto *v = new QVBoxLayout(central);
    v->setContentsMargins(6, 6, 6, 0);
    v->addWidget(buildFilterBar());
    v->addWidget(split, 1);
    setCentralWidget(central);

    // Status bar
    m_connLabel = new QLabel;
    m_countLabel = new QLabel;
    m_rateLabel = new QLabel;
    m_dropLabel = new QLabel;
    statusBar()->addWidget(m_connLabel, 1);
    statusBar()->addPermanentWidget(m_dropLabel);
    statusBar()->addPermanentWidget(m_rateLabel);
    statusBar()->addPermanentWidget(m_countLabel);
}

QWidget *MainWindow::buildTargetPanel()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);

    v->addWidget(new QLabel(tr("<b>Watch by name</b> — also applies to processes that start later")));
    auto *row = new QHBoxLayout;
    m_watchName = new QLineEdit;
    m_watchName->setPlaceholderText(tr("process name, e.g. myservice"));
    m_watchName->setAccessibleName(tr("Process name to watch"));
    auto *add = new QPushButton(tr("Watch"));
    row->addWidget(m_watchName, 1);
    row->addWidget(add);
    v->addLayout(row);
    m_watchFailures = new QCheckBox(tr("Record failures only"));
    v->addWidget(m_watchFailures);
    connect(add, &QPushButton::clicked, this, &MainWindow::addWatch);
    connect(m_watchName, &QLineEdit::returnPressed, this, &MainWindow::addWatch);

    v->addWidget(new QLabel(tr("<b>Active watches</b>")));
    m_watches = new QListWidget;
    m_watches->setMaximumHeight(120);
    v->addWidget(m_watches);
    auto *remove = new QPushButton(tr("Stop watching selected"));
    connect(remove, &QPushButton::clicked, this, &MainWindow::removeSelectedWatch);
    v->addWidget(remove);

    auto *procRow = new QHBoxLayout;
    procRow->addWidget(new QLabel(tr("<b>Processes</b> — double-click to watch")), 1);
    auto *refresh = new QPushButton(tr("Refresh"));
    procRow->addWidget(refresh);
    v->addLayout(procRow);
    m_processes = new QTableWidget(0, 5);
    m_processes->setHorizontalHeaderLabels({tr("PID"), tr("Name"), tr("Parent"), tr("Lens"), tr("Watched")});
    m_processes->horizontalHeaderItem(3)->setToolTip(
        tr("Whether libperiscope.so is loaded: only these processes can be traced"));
    m_processes->verticalHeader()->setVisible(false);
    m_processes->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_processes->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_processes->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_processes->setSortingEnabled(true);
    v->addWidget(m_processes, 1);
    connect(refresh, &QPushButton::clicked, this, [this] { m_listProcessesId = m_client->listProcesses(); });
    connect(m_processes, &QTableWidget::cellDoubleClicked, this, [this](int r, int) { watchProcessRow(r); });

    w->setMinimumWidth(300);
    return w;
}

QWidget *MainWindow::buildFilterBar()
{
    auto *w = new QWidget;
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);

    m_fProcess = new QLineEdit;
    m_fProcess->setPlaceholderText(tr("Process name or PID"));
    m_fProcess->setAccessibleName(tr("Filter by process"));
    m_fProcess->setClearButtonEnabled(true);
    m_fPath = new QLineEdit;
    m_fPath->setPlaceholderText(tr("Path contains…"));
    m_fPath->setAccessibleName(tr("Filter by path"));
    m_fPath->setClearButtonEnabled(true);
    m_fRegex = new QCheckBox(tr("Regex"));
    m_fCall = new QComboBox;
    m_fCall->setAccessibleName(tr("Filter by call"));
    m_fCall->addItem(tr("All calls"), 0);
    for (quint16 c = PWP_CALL_OPEN; c <= PWP_CALL_LAST; c++)
        m_fCall->addItem(EventStore::callName(c), c);
    m_fFailures = new QCheckBox(tr("Failures only"));
    m_follow = new QCheckBox(tr("Follow"));
    m_follow->setChecked(true);
    m_follow->setToolTip(tr("Keep the newest event in view"));

    h->addWidget(m_fProcess, 1);
    h->addWidget(m_fPath, 3);
    h->addWidget(m_fRegex);
    h->addWidget(m_fCall);
    h->addWidget(m_fFailures);
    h->addWidget(m_follow);

    auto *debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(200);
    connect(debounce, &QTimer::timeout, this, &MainWindow::applyFilter);
    auto later = [debounce] { debounce->start(); };
    connect(m_fProcess, &QLineEdit::textChanged, this, later);
    connect(m_fPath, &QLineEdit::textChanged, this, later);
    connect(m_fRegex, &QCheckBox::toggled, this, &MainWindow::applyFilter);
    connect(m_fCall, &QComboBox::currentIndexChanged, this, &MainWindow::applyFilter);
    connect(m_fFailures, &QCheckBox::toggled, this, &MainWindow::applyFilter);
    return w;
}

// -------------------------------------------------------------- connection

void MainWindow::connectTo(const QString &host, quint16 port)
{
    m_host->setText(host);
    m_port->setValue(port);
    if (!m_client->isConnected())
        toggleConnection();
}

void MainWindow::toggleConnection()
{
    if (m_client->isConnected()) {
        m_client->disconnectFromDaemon();
        return;
    }
    QSettings s;
    s.setValue("target/host", m_host->text().trimmed());
    s.setValue("target/port", m_port->value());
    m_connLabel->setText(tr("Connecting to %1:%2…").arg(m_host->text().trimmed()).arg(m_port->value()));
    m_client->connectTo(m_host->text().trimmed(), quint16(m_port->value()));
}

void MainWindow::setConnectedUi(bool connected)
{
    if (!connected)
        m_actionIds.clear();
    m_connectAct->setText(connected ? tr("Disconnect") : tr("Connect"));
    m_host->setEnabled(!connected);
    m_port->setEnabled(!connected);
    if (!connected)
        m_connLabel->setText(tr("Not connected"));
}

void MainWindow::onConnected()
{
    setConnectedUi(true);
    m_connLabel->setText(tr("Connected to %1").arg(m_client->peer()));
    if (!m_watchOnConnect.isEmpty()) {
        m_actionIds.insert(m_client->watchName(m_watchOnConnect, false));
        m_watchOnConnect.clear();
    }
    m_listWatchesId = m_client->listWatches();
    m_listProcessesId = m_client->listProcesses();
}

void MainWindow::onDisconnected(const QString &reason)
{
    setConnectedUi(false);
    m_connLabel->setText(tr("Not connected (%1)").arg(reason));
}

void MainWindow::onHello(const QJsonObject &obj)
{
    m_connLabel->setText(tr("Connected to %1 — %2 on %3 %4")
                             .arg(m_client->peer(), obj.value("daemon").toString(),
                                  obj.value("os").toString(), obj.value("arch").toString()));
}

void MainWindow::onReply(const QJsonObject &obj)
{
    const int id = obj.value("id").toInt();
    const bool wasAction = m_actionIds.remove(id);
    if (!obj.value("ok").toBool()) {
        statusBar()->showMessage(tr("Daemon: %1").arg(obj.value("error").toString()), 5000);
        return;
    }
    if (id == m_listWatchesId) {
        m_watches->clear();
        for (const auto &v : obj.value("watches").toArray()) {
            const QJsonObject w = v.toObject();
            const bool byPid = w.value("match").toString() == QLatin1String("pid");
            const QString value = byPid ? QString::number(w.value("value").toInt())
                                        : w.value("value").toString();
            auto *item = new QListWidgetItem(
                (byPid ? tr("PID %1") : tr("%1")).arg(value) +
                (w.value("failures_only").toBool() ? tr("  (failures only)") : QString()));
            item->setData(Qt::UserRole, byPid);
            item->setData(Qt::UserRole + 1, value);
            m_watches->addItem(item);
        }
    } else if (id == m_listProcessesId) {
        m_processes->setSortingEnabled(false);
        const QJsonArray procs = obj.value("processes").toArray();
        m_processes->setRowCount(procs.size());
        int r = 0;
        for (const auto &v : procs) {
            const QJsonObject p = v.toObject();
            auto *pid = new QTableWidgetItem;
            pid->setData(Qt::DisplayRole, p.value("pid").toInt());
            m_processes->setItem(r, 0, pid);
            m_processes->setItem(r, 1, new QTableWidgetItem(p.value("name").toString()));
            auto *ppid = new QTableWidgetItem;
            if (p.value("ppid").toInt() > 0)
                ppid->setData(Qt::DisplayRole, p.value("ppid").toInt());
            m_processes->setItem(r, 2, ppid);
            // lens: true, false, or null when the daemon cannot tell (older
            // daemons do not send it at all).
            const QJsonValue lens = p.value("lens");
            m_processes->setItem(r, 3, new QTableWidgetItem(lens.isBool() ? (lens.toBool() ? tr("yes") : tr("no"))
                                                                         : QString()));
            m_processes->setItem(r, 4, new QTableWidgetItem(p.value("watched").toBool() ? tr("yes") : QString()));
            r++;
        }
        m_processes->setSortingEnabled(true);
        m_processes->sortItems(m_processes->horizontalHeader()->sortIndicatorSection(),
                               m_processes->horizontalHeader()->sortIndicatorOrder());
    } else if (wasAction) {
        // A watch or unwatch went through: refresh both lists.
        m_listWatchesId = m_client->listWatches();
        m_listProcessesId = m_client->listProcesses();
    }
}

void MainWindow::onStatus(const QJsonObject &obj)
{
    for (const auto &v : obj.value("rings").toArray()) {
        const QJsonObject r = v.toObject();
        const qint32 pid = r.value("pid").toInt();
        m_drops[pid] = quint64(r.value("dropped").toDouble());
        m_dropNames[pid] = r.value("name").toString();
    }
}

// ----------------------------------------------------------------- watches

void MainWindow::addWatch()
{
    const QString name = m_watchName->text().trimmed();
    if (name.isEmpty())
        return;
    if (!m_client->isConnected()) {
        statusBar()->showMessage(tr("Connect to a target first"), 4000);
        return;
    }
    m_actionIds.insert(m_client->watchName(name, m_watchFailures->isChecked()));
    m_watchName->clear();
}

void MainWindow::removeSelectedWatch()
{
    auto *item = m_watches->currentItem();
    if (!item)
        return;
    const QString value = item->data(Qt::UserRole + 1).toString();
    if (item->data(Qt::UserRole).toBool())
        m_actionIds.insert(m_client->unwatchPid(value.toInt()));
    else
        m_actionIds.insert(m_client->unwatchName(value));
}

void MainWindow::watchProcessRow(int row)
{
    auto *name = m_processes->item(row, 1);
    if (name)
        m_actionIds.insert(m_client->watchName(name->text(), m_watchFailures->isChecked()));
}

// ------------------------------------------------------------------ events

void MainWindow::applyFilter()
{
    EventFilter f;
    f.process = m_fProcess->text().trimmed();
    f.path = m_fPath->text();
    f.pathIsRegex = m_fRegex->isChecked();
    f.failuresOnly = m_fFailures->isChecked();
    f.call = quint16(m_fCall->currentData().toUInt());
    m_model->setFilter(f);
    m_fPath->setStyleSheet(m_model->filterValid() ? QString()
                                                  : QStringLiteral("QLineEdit { color: #B91C1C; }"));
    m_detail->clear();
    updateStatusBar();
}

void MainWindow::showDetail()
{
    const int i = m_model->storeRow(m_table->currentIndex().row());
    if (i < 0) {
        m_detail->clear();
        return;
    }
    const EventStore &s = *m_store;
    auto esc = [](const QString &t) { return t.toHtmlEscaped(); };
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(s.timeNs(i) / 1000000);

    int samePath = 0, sameFailed = 0;
    for (int k = 0; k < s.size(); k++)
        if (s.pathId(k) == s.pathId(i)) {
            samePath++;
            if (s.failed(k))
                sameFailed++;
        }

    QString html = QStringLiteral("<table cellspacing='0' cellpadding='3'>");
    auto row = [&](const QString &k, const QString &v) {
        html += QStringLiteral("<tr><td style='color:#4B5563'>%1</td><td>%2</td></tr>").arg(k, v);
    };
    row(tr("Path"), QStringLiteral("<b>%1</b>").arg(esc(s.path(i))));
    row(tr("Call"), esc(EventStore::callName(s.call(i))));
    row(tr("Result"), s.failed(i)
            ? QStringLiteral("<b style='color:#B45309'>%1</b> (errno %2)").arg(esc(s.errName(i))).arg(s.err(i))
            : QString::number(s.result(i)));
    row(tr("Flags"), esc(EventStore::flagsText(s.flags(i))));
    if (s.flags(i) & PWP_O_CREAT)
        row(tr("Mode"), QStringLiteral("0%1").arg(s.mode(i), 0, 8));
    row(tr("Process"), QStringLiteral("%1 (PID %2, thread %3)").arg(esc(s.processName(i))).arg(s.pid(i)).arg(s.tid(i)));
    row(tr("Time"), t.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")));
    row(tr("Same path"), tr("%n event(s) in this session", nullptr, samePath) +
                             (sameFailed ? tr(", %1 failed").arg(sameFailed) : QString()));
    html += QStringLiteral("</table>");
    const QString e = s.errName(i);
    if (e == QLatin1String("EACCES") || e == QLatin1String("EPERM"))
        html += tr("<p>Permission denied. On images with security policies, check the "
                   "process's secpol type with <code>secpolmonitor</code> or the policy "
                   "for this path.</p>");
    m_detail->setHtml(html);
}

void MainWindow::selectFirstFailure()
{
    for (int r = 0; r < m_model->rowCount(); r++)
        if (m_store->failed(m_model->storeRow(r))) {
            m_follow->setChecked(false);
            m_table->selectRow(r);
            m_table->scrollTo(m_model->index(r, 0));
            return;
        }
}

void MainWindow::updateStatusBar()
{
    const int total = m_store->size();
    m_countLabel->setText(tr("%1 events · %2 shown · %3 failures shown")
                              .arg(total).arg(m_model->rowCount()).arg(m_model->visibleFailures()));
    if (m_rateClock.elapsed() >= 1000) {
        const double rate = (total - m_rateBase) * 1000.0 / double(m_rateClock.elapsed());
        m_rateLabel->setText(tr("%1 events/s").arg(rate, 0, 'f', 0));
        m_rateBase = total;
        m_rateClock.restart();
    }
    quint64 drops = 0;
    QStringList who;
    for (auto it = m_drops.constBegin(); it != m_drops.constEnd(); ++it)
        if (it.value()) {
            drops += it.value();
            who << QStringLiteral("%1[%2]: %3").arg(m_dropNames.value(it.key())).arg(it.key()).arg(it.value());
        }
    m_dropLabel->setVisible(drops > 0);
    m_dropLabel->setText(tr("<b style='color:#B45309'>%1 dropped</b>").arg(drops));
    m_dropLabel->setToolTip(tr("Events lost because a ring buffer was full:\n%1").arg(who.join('\n')));
}

void MainWindow::clearEvents()
{
    m_store->clear();
    m_frames.clear();
    m_unsaved = false;
    m_detail->clear();
}

// ------------------------------------------------------------------- files

void MainWindow::saveCapture()
{
    const QString file = QFileDialog::getSaveFileName(this, tr("Save capture"),
        QStringLiteral("periscope-%1.pscap").arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")),
        tr("Periscope captures (*.pscap)"));
    if (file.isEmpty())
        return;
    QString err;
    if (!Capture::save(file, m_frames, &err)) {
        QMessageBox::warning(this, tr("Save capture"), tr("Could not save %1: %2").arg(file, err));
        return;
    }
    m_unsaved = false;
    statusBar()->showMessage(tr("Saved %1").arg(file), 4000);
}

void MainWindow::openCaptureDialog()
{
    const QString file = QFileDialog::getOpenFileName(this, tr("Open capture"), QString(),
                                                      tr("Periscope captures (*.pscap)"));
    if (!file.isEmpty())
        openCapture(file);
}

bool MainWindow::openCapture(const QString &file)
{
    if (m_client->isConnected())
        m_client->disconnectFromDaemon();
    clearEvents();
    QString err;
    const bool ok = Capture::load(file, m_store, &m_frames, &err);
    if (!ok)
        QMessageBox::warning(this, tr("Open capture"), tr("Could not open %1: %2").arg(file, err));
    m_connLabel->setText(tr("Capture: %1").arg(file));
    updateStatusBar();
    return ok;
}

void MainWindow::exportText()
{
    const QString file = QFileDialog::getSaveFileName(this, tr("Export shown events as text"),
                                                      QStringLiteral("periscope.txt"),
                                                      tr("Text files (*.txt)"));
    if (file.isEmpty())
        return;
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Export"), f.errorString());
        return;
    }
    for (int r = 0; r < m_model->rowCount(); r++)
        f.write(m_store->straceLine(m_model->storeRow(r)).toUtf8() + '\n');
    if (!f.commit())
        QMessageBox::warning(this, tr("Export"), f.errorString());
    else
        statusBar()->showMessage(tr("Exported %1 events").arg(m_model->rowCount()), 4000);
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("About Periscope"),
        tr("<h3>Periscope %1</h3>"
           "<p>See which files your QNX processes open, live.</p>"
           "<p>Licensed under the Apache License 2.0.</p>")
            .arg(QApplication::applicationVersion()));
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_unsaved && m_store->size() > 0) {
        const auto b = QMessageBox::question(this, tr("Quit Periscope"),
            tr("This session has %1 events that are not saved. Quit anyway?").arg(m_store->size()),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (b == QMessageBox::Cancel) {
            e->ignore();
            return;
        }
        if (b == QMessageBox::Save) {
            saveCapture();
            if (m_unsaved) {
                e->ignore();
                return;
            }
        }
    }
    QSettings s;
    s.setValue("window/geometry", saveGeometry());
    s.setValue("window/state", saveState());
    e->accept();
}
