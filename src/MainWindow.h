// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QMainWindow>
#include <QSet>

class QAction;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;
class QTableView;
class QTableWidget;
class QTextBrowser;
class EventModel;
class EventStore;
class PwpClient;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Used by --connect and --open on the command line.
    void connectTo(const QString &host, quint16 port);
    bool openCapture(const QString &file);
    void watchOnConnect(const QString &name) { m_watchOnConnect = name; }
    void selectFirstFailure();

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void buildUi();
    QWidget *buildTargetPanel();
    QWidget *buildFilterBar();
    void toggleConnection();
    void onConnected();
    void onDisconnected(const QString &reason);
    void onHello(const QJsonObject &obj);
    void onReply(const QJsonObject &obj);
    void onStatus(const QJsonObject &obj);
    void addWatch();
    void removeSelectedWatch();
    void watchProcessRow(int row);
    void applyFilter();
    void showDetail();
    void updateStatusBar();
    void saveCapture();
    void openCaptureDialog();
    void exportText();
    void clearEvents();
    void showAbout();
    void setConnectedUi(bool connected);

    EventStore *m_store;
    EventModel *m_model;
    PwpClient *m_client;
    QByteArray m_frames;          // capture of the session so far
    bool m_unsaved = false;

    // Toolbar
    QLineEdit *m_host;
    QSpinBox *m_port;
    QAction *m_connectAct;

    // Target panel
    QLineEdit *m_watchName;
    QCheckBox *m_watchFailures;
    QListWidget *m_watches;
    QTableWidget *m_processes;

    // Events
    QLineEdit *m_fProcess;
    QLineEdit *m_fPath;
    QCheckBox *m_fRegex;
    QComboBox *m_fCall;
    QCheckBox *m_fFailures;
    QCheckBox *m_follow;
    QTableView *m_table;
    QTextBrowser *m_detail;

    // Status bar
    QLabel *m_connLabel;
    QLabel *m_countLabel;
    QLabel *m_rateLabel;
    QLabel *m_dropLabel;
    QElapsedTimer m_rateClock;
    int m_rateBase = 0;
    QHash<qint32, quint64> m_drops; // pid -> dropped events
    QHash<qint32, QString> m_dropNames;
    int m_listProcessesId = 0;
    int m_listWatchesId = 0;
    QString m_watchOnConnect;
    QSet<int> m_actionIds; // watch/unwatch commands awaiting a reply
};
