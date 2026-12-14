#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QHostAddress>
#include <QWidget>

class QLineEdit;
class QComboBox;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QLabel;
class UdpChat;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

private slots:
    void startNetwork();
    void stopNetwork();
    void refreshPeers();
    void sendText();
    void onMessageReceived(const QString& fromName, const QString& text, const QHostAddress& sender, quint16 senderPort, const QString& messageId);
    void onPeerFound(const QString& id, const QString& name, const QHostAddress& address, quint16 port);
    void onPeerLeft(const QString& id, const QString& name);
    void onDeliveryConfirmed(const QString& messageId);
    void onNetworkError(const QString& message);
    void onLogLine(const QString& line);

private:
    void setupUi();
    void log(const QString& line);

    UdpChat* m_chat = nullptr;
    QLineEdit* m_nameEdit = nullptr;
    QSpinBox* m_portSpin = nullptr;
    QComboBox* m_peerCombo = nullptr;
    QListWidget* m_peersList = nullptr;
    QPlainTextEdit* m_log = nullptr;
    QLineEdit* m_messageEdit = nullptr;
    QPushButton* m_startBtn = nullptr;
    QPushButton* m_stopBtn = nullptr;
    QPushButton* m_refreshBtn = nullptr;
    QPushButton* m_sendBtn = nullptr;
    QLabel* m_status = nullptr;
};

#endif