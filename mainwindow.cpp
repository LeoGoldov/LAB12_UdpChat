#include "mainwindow.h"
#include "udpchat.h"
#include <QComboBox>
#include <QDebug>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget* parent) : QWidget(parent)
{
    m_chat = new UdpChat(this);
    setupUi();
    connect(m_chat, &UdpChat::messageReceived, this, &MainWindow::onMessageReceived);
    connect(m_chat, &UdpChat::peerFound, this, &MainWindow::onPeerFound);
    connect(m_chat, &UdpChat::peerLeft, this, &MainWindow::onPeerLeft);
    connect(m_chat, &UdpChat::deliveryConfirmed, this, &MainWindow::onDeliveryConfirmed);
    connect(m_chat, &UdpChat::networkError, this, &MainWindow::onNetworkError);
    connect(m_chat, &UdpChat::logLine, this, &MainWindow::onLogLine);
    log(QStringLiteral("[INIT] локальные IPv4: %1").arg(UdpChat::localAddresses().join(", ")));
}

MainWindow::~MainWindow() { if (m_chat) m_chat->stop(); }

void MainWindow::setupUi()
{
    setWindowTitle(QStringLiteral("UdpChat — чат по UDP"));
    resize(900, 640);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    auto* topRow = new QHBoxLayout();
    m_nameEdit = new QLineEdit(this); m_nameEdit->setText("User1");
    m_portSpin = new QSpinBox(this); m_portSpin->setRange(1024, 65535); m_portSpin->setValue(45454);
    m_startBtn = new QPushButton("Старт", this);
    m_stopBtn = new QPushButton("Стоп", this);
    m_refreshBtn = new QPushButton("Обновить соседей", this);
    topRow->addWidget(new QLabel("Имя:", this)); topRow->addWidget(m_nameEdit);
    topRow->addWidget(new QLabel("Порт:", this)); topRow->addWidget(m_portSpin);
    topRow->addWidget(m_startBtn); topRow->addWidget(m_stopBtn); topRow->addWidget(m_refreshBtn);
    root->addLayout(topRow);

    auto* peersRow = new QHBoxLayout();
    m_peersList = new QListWidget(this); m_peersList->setMaximumWidth(300);
    peersRow->addWidget(m_peersList);
    auto* rightPanel = new QVBoxLayout();
    m_peerCombo = new QComboBox(this);
    m_messageEdit = new QLineEdit(this); m_messageEdit->setPlaceholderText("Сообщение...");
    m_sendBtn = new QPushButton("Отправить", this);
    rightPanel->addWidget(new QLabel("Кому:", this));
    rightPanel->addWidget(m_peerCombo);
    rightPanel->addWidget(m_messageEdit);
    rightPanel->addWidget(m_sendBtn);

    auto* chatLog = new QPlainTextEdit(this); chatLog->setReadOnly(true); chatLog->setObjectName("chatLog");
    rightPanel->addWidget(chatLog, 1);
    peersRow->addLayout(rightPanel, 1);
    root->addLayout(peersRow, 1);

    m_log = new QPlainTextEdit(this); m_log->setReadOnly(true); m_log->setMaximumHeight(140);
    root->addWidget(m_log);
    m_status = new QLabel(this);
    root->addWidget(m_status);

    connect(m_startBtn, &QPushButton::clicked, this, &MainWindow::startNetwork);
    connect(m_stopBtn, &QPushButton::clicked, this, &MainWindow::stopNetwork);
    connect(m_refreshBtn, &QPushButton::clicked, this, &MainWindow::refreshPeers);
    connect(m_sendBtn, &QPushButton::clicked, this, &MainWindow::sendText);
    connect(m_messageEdit, &QLineEdit::returnPressed, this, &MainWindow::sendText);
    connect(m_peersList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0) m_peerCombo->setCurrentIndex(row);
        });
}

void MainWindow::log(const QString& line) { m_log->appendPlainText(line); qDebug().noquote() << line; }

void MainWindow::startNetwork()
{
    QString error;
    if (!m_chat->start(m_nameEdit->text().trimmed(), quint16(m_portSpin->value()), &error)) {
        m_status->setText(error); log(QStringLiteral("[ERROR] %1").arg(error)); return;
    }
    m_startBtn->setEnabled(false); m_stopBtn->setEnabled(true);
    m_status->setText(QStringLiteral("Сеть запущена на порту %1").arg(m_portSpin->value()));
}

void MainWindow::stopNetwork()
{
    m_chat->stop();
    m_startBtn->setEnabled(true); m_stopBtn->setEnabled(false);
    m_peersList->clear(); m_peerCombo->clear();
    m_status->setText("Сеть остановлена");
}

void MainWindow::refreshPeers() { if (!m_chat->isRunning()) return; m_chat->discover(); }

void MainWindow::sendText()
{
    const QString text = m_messageEdit->text().trimmed();
    if (text.isEmpty() || m_peerCombo->currentIndex() < 0) return;
    const QString addrStr = m_peerCombo->itemData(m_peerCombo->currentIndex(), Qt::UserRole + 1).toString();
    const quint16 port = quint16(m_peerCombo->itemData(m_peerCombo->currentIndex(), Qt::UserRole + 2).toUInt());
    QString error;
    const QString msgId = m_chat->sendMessage(QHostAddress(addrStr), port, text, true, &error);
    if (msgId.isEmpty()) { m_status->setText(error); return; }
    if (auto* chatLog = findChild<QPlainTextEdit*>("chatLog")) chatLog->appendPlainText(QStringLiteral("[Я] %1").arg(text));
    m_messageEdit->clear();
}

void MainWindow::onMessageReceived(const QString& fromName, const QString& text, const QHostAddress&, quint16, const QString&)
{
    if (auto* chatLog = findChild<QPlainTextEdit*>("chatLog")) chatLog->appendPlainText(QStringLiteral("[%1] %2").arg(fromName, text));
}

void MainWindow::onPeerFound(const QString& id, const QString& name, const QHostAddress& address, quint16 port)
{
    for (int i = 0; i < m_peersList->count(); ++i)
        if (m_peersList->item(i)->data(Qt::UserRole).toString() == id) return;
    auto* item = new QListWidgetItem(QStringLiteral("%1 (%2:%3)").arg(name, address.toString()).arg(port));
    item->setData(Qt::UserRole, id); item->setData(Qt::UserRole + 1, address.toString()); item->setData(Qt::UserRole + 2, port);
    m_peersList->addItem(item);
    m_peerCombo->addItem(item->text(), id);
    m_peerCombo->setItemData(m_peerCombo->count() - 1, address.toString(), Qt::UserRole + 1);
    m_peerCombo->setItemData(m_peerCombo->count() - 1, port, Qt::UserRole + 2);
    m_status->setText(QStringLiteral("Найден сосед: %1").arg(name));
}

void MainWindow::onPeerLeft(const QString& id, const QString& name)
{
    for (int i = 0; i < m_peersList->count(); ++i)
        if (m_peersList->item(i)->data(Qt::UserRole).toString() == id) { delete m_peersList->takeItem(i); break; }
    for (int i = 0; i < m_peerCombo->count(); ++i)
        if (m_peerCombo->itemData(i).toString() == id) { m_peerCombo->removeItem(i); break; }
    m_status->setText(QStringLiteral("Сосед ушёл: %1").arg(name));
}

void MainWindow::onDeliveryConfirmed(const QString& messageId) { log(QStringLiteral("[ACK] доставлено: %1").arg(messageId.left(8))); }
void MainWindow::onNetworkError(const QString& message) { m_status->setText(message); log(QStringLiteral("[NET-ERROR] %1").arg(message)); }
void MainWindow::onLogLine(const QString& line) { log(line); }