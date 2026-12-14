#ifndef UDPCHAT_H
#define UDPCHAT_H

#include <QHostAddress>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class QUdpSocket;

class UdpChat : public QObject
{
    Q_OBJECT
public:
    explicit UdpChat(QObject* parent = nullptr);

    bool start(const QString& name, quint16 chatPort, QString* error);
    void stop();
    bool isRunning() const;

    QString instanceId() const { return m_id; }
    QString name() const { return m_name; }
    quint16 chatPort() const { return m_chatPort; }

    void discover();
    void sendBye();
    QString sendMessage(const QHostAddress& address, quint16 port, const QString& text, bool requestAck, QString* error);

    static QStringList localAddresses();

signals:
    void messageReceived(const QString& fromName, const QString& text, const QHostAddress& sender, quint16 senderPort, const QString& messageId);
    void peerFound(const QString& id, const QString& name, const QHostAddress& address, quint16 port);
    void peerLeft(const QString& id, const QString& name);
    void deliveryConfirmed(const QString& messageId);
    void networkError(const QString& message);
    void logLine(const QString& line);

private slots:
    void readChatSocket();
    void readDiscoverySocket();

private:
    void readSocket(QUdpSocket* socket);
    void handlePacket(const QJsonObject& packet, const QHostAddress& sender, quint16 senderPort);
    bool send(const QJsonObject& packet, const QHostAddress& address, quint16 port);
    static QList<QHostAddress> broadcastTargets();

    QUdpSocket* m_chatSocket = nullptr;
    QUdpSocket* m_discoverySocket = nullptr;
    QString m_id;
    QString m_name;
    quint16 m_chatPort = 0;
};

#endif