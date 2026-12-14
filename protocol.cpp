#include "protocol.h"
#include <QJsonDocument>
#include <QJsonParseError>

namespace Protocol
{
    QByteArray encode(const QJsonObject& packet)
    {
        return QJsonDocument(packet).toJson(QJsonDocument::Compact);
    }

    bool decode(const QByteArray& datagram, QJsonObject* packet, QString* error)
    {
        if (datagram.isEmpty()) {
            if (error) *error = QStringLiteral("Пустая датаграмма");
            return false;
        }
        if (datagram.size() > kMaxDatagramSize) {
            if (error) *error = QStringLiteral("Датаграмма больше допустимого размера: %1 байт").arg(datagram.size());
            return false;
        }

        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(datagram, &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            if (error) *error = QStringLiteral("Датаграмма не разобрана: %1").arg(parseError.errorString());
            return false;
        }
        if (!document.isObject()) {
            if (error) *error = QStringLiteral("Ожидался JSON-объект");
            return false;
        }

        const QJsonObject object = document.object();
        if (!object.value(QStringLiteral("type")).isString() || !object.value(QStringLiteral("id")).isString()) {
            if (error) *error = QStringLiteral("В пакете нет обязательных полей type и id");
            return false;
        }

        if (packet) *packet = object;
        return true;
    }
}