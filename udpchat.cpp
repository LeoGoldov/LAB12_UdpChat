#include "udpchat.h"
#include "protocol.h"
#include <QAbstractSocket>
#include <QDebug>
#include <QJsonObject>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QUdpSocket>
#include <QUuid>

UdpChat::UdpChat(QObject* parent) : QObject(parent) {}

QStringList UdpChat::localAddresses()
{
    QStringList result;
    const auto entries = QNetworkInterface::allAddresses();
    for (const QHostAddress& address : entries) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback())
            result << address.toString();
    }
    return result;
}

QList<QHostAddress> UdpChat::broadcastTargets()
{
    QList<QHostAddress> targets;
    const auto addTarget = [&targets](const QHostAddress& address) {
        if (!address.isNull() && !targets.contains(address))
            targets.append(address);
        };
    addTarget(QHostAddress::Broadcast);
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)) continue;
        if (flags & QNetworkInterface::IsLoopBack) continue;
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol) continue;
            addTarget(entry.broadcast());
        }
    }
    addTarget(QHostAddress::LocalHost);
    return targets;
}

bool UdpChat::start(const QString& name, quint16 chatPort, QString* error)
{
    stop();
    m_name = name;
    m_id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_chatSocket = new QUdpSocket(this);
    m_discoverySocket = new QUdpSocket(this);
    connect(m_chatSocket, &QUdpSocket::readyRead, this, &UdpChat::readChatSocket);
    connect(m_discoverySocket, &QUdpSocket::readyRead, this, &UdpChat::readDiscoverySocket);
    connect(m_chatSocket, &QUdpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit networkError(QStringLiteral("Ошибка сокета чата: %1").arg(m_chatSocket->errorString()));
        });
    connect(m_discoverySocket, &QUdpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit networkError(QStringLiteral("Ошибка сокета обнаружения: %1").arg(m_discoverySocket->errorString()));
        });

    if (!m_chatSocket->bind(QHostAddress::AnyIPv4, chatPort, QUdpSocket::DontShareAddress)) {
        if (error) *error = QStringLiteral("Порт %1 занят или недоступен: %2").arg(chatPort).arg(m_chatSocket->errorString());
        stop(); return false;
    }
    if (!m_discoverySocket->bind(QHostAddress::AnyIPv4, Protocol::kDiscoveryPort, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        if (error) *error = QStringLiteral("Не удалось открыть порт обнаружения %1: %2").arg(Protocol::kDiscoveryPort).arg(m_discoverySocket->errorString());
        stop(); return false;
    }
    m_chatPort = chatPort;
    emit logLine(QStringLiteral("[BIND] чат на порту %1, обнаружение на порту %2").arg(chatPort).arg(Protocol::kDiscoveryPort));
    discover();
    return true;
}

void UdpChat::stop()
{
    if (m_chatSocket) sendBye();
    if (m_chatSocket) { m_chatSocket->close(); m_chatSocket->deleteLater(); m_chatSocket = nullptr; }
    if (m_discoverySocket) { m_discoverySocket->close(); m_discoverySocket->deleteLater(); m_discoverySocket = nullptr; }
    m_chatPort = 0;
}

bool UdpChat::isRunning() const
{
    return m_chatSocket && m_chatSocket->state() == QAbstractSocket::BoundState;
}

bool UdpChat::send(const QJsonObject& packet, const QHostAddress& address, quint16 port)
{
    if (!m_chatSocket) { emit networkError(QStringLiteral("Сокет не создан")); return false; }
    const QByteArray datagram = Protocol::encode(packet);
    if (datagram.size() > Protocol::kMaxDatagramSize) {
        emit networkError(QStringLiteral("Пакет слишком велик"));
        return false;
    }
    const qint64 written = m_chatSocket->writeDatagram(datagram, address, port);
    if (written != datagram.size()) {
        emit networkError(QStringLiteral("Отправка не выполнена: %1").arg(m_chatSocket->errorString()));
        return false;
    }
    return true;
}

void UdpChat::discover()
{
    if (!isRunning()) return;
    QJsonObject packet;
    packet["type"] = "hello";
    packet["id"] = m_id;
    packet["name"] = m_name;
    packet["port"] = int(m_chatPort);
    const auto targets = broadcastTargets();
    for (const QHostAddress& address : targets) send(packet, address, Protocol::kDiscoveryPort);
    emit logLine(QStringLiteral("[DISCOVER] объявление разослано на %1 адресов").arg(targets.size()));
}

void UdpChat::sendBye()
{
    if (!isRunning()) return;
    QJsonObject packet;
    packet["type"] = "bye";
    packet["id"] = m_id;
    packet["name"] = m_name;
    for (const QHostAddress& address : broadcastTargets()) send(packet, address, Protocol::kDiscoveryPort);
}

QString UdpChat::sendMessage(const QHostAddress& address, quint16 port, const QString& text, bool requestAck, QString* error)
{
    if (!isRunning()) { if (error) *error = QStringLiteral("Сеть не запущена"); return {}; }
    if (text.trimmed().isEmpty()) { if (error) *error = QStringLiteral("Пустое сообщение"); return {}; }
    const QString messageId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QJsonObject packet;
    packet["type"] = "msg";
    packet["id"] = m_id;
    packet["name"] = m_name;
    packet["port"] = int(m_chatPort);
    packet["msgId"] = messageId;
    packet["text"] = text;
    packet["ack"] = requestAck;
    if (!send(packet, address, port)) return {};
    emit logLine(QStringLiteral("[SEND] %1:%2, код %3").arg(address.toString()).arg(port).arg(messageId.left(8)));
    return messageId;
}

void UdpChat::readChatSocket() { readSocket(m_chatSocket); }
void UdpChat::readDiscoverySocket() { readSocket(m_discoverySocket); }

void UdpChat::readSocket(QUdpSocket* socket)
{
    if (!socket) return;
    while (socket->hasPendingDatagrams()) {
        QByteArray buffer(int(socket->pendingDatagramSize()), Qt::Uninitialized);
        QHostAddress sender; quint16 senderPort = 0;
        const qint64 read = socket->readDatagram(buffer.data(), buffer.size(), &sender, &senderPort);
        if (read < 0) continue;
        buffer.resize(int(read));
        QJsonObject packet; QString parseProblem;
        if (!Protocol::decode(buffer, &packet, &parseProblem)) {
            emit logLine(QStringLiteral("[DROP] %1").arg(parseProblem));
            continue;
        }
        handlePacket(packet, sender, senderPort);
    }
}

void UdpChat::handlePacket(const QJsonObject& packet, const QHostAddress& sender, quint16 senderPort)
{
    const QString senderId = packet["id"].toString();
    if (senderId == m_id) return;
    const QString type = packet["type"].toString();
    const QString senderName = packet["name"].toString();
    const int declaredPort = packet["port"].toInt(0);
    const quint16 senderChatPort = declaredPort > 0 ? quint16(declaredPort) : senderPort;

    if (type == "hello") {
        emit peerFound(senderId, senderName, sender, senderChatPort);
        QJsonObject answer; answer["type"] = "hello_ack"; answer["id"] = m_id; answer["name"] = m_name; answer["port"] = int(m_chatPort);
        send(answer, sender, senderChatPort);
        return;
    }
    if (type == "hello_ack") {
        emit peerFound(senderId, senderName, sender, senderChatPort);
        return;
    }
    if (type == "msg") {
        const QString messageId = packet["msgId"].toString();
        emit messageReceived(senderName, packet["text"].toString(), sender, senderChatPort, messageId);
        if (packet["ack"].toBool()) {
            QJsonObject conf; conf["type"] = "ack"; conf["id"] = m_id; conf["ackFor"] = messageId;
            send(conf, sender, senderChatPort);
        }
        return;
    }
    if (type == "ack") {
        emit deliveryConfirmed(packet["ackFor"].toString());
        return;
    }
    if (type == "bye") {
        emit peerLeft(senderId, senderName);
        return;
    }
}