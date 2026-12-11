#pragma once

#include "transport.h"

#include <QQueue>
#include <QTimer>
#include <QVariantMap>
#include <optional>

namespace Mv7 { struct Setting; }

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit Backend(Transport &transport, QObject *parent = nullptr);

    QVariantMap values() const { return m_values; }
    bool connected() const { return m_status == Transport::Status::Connected; }
    bool busy() const { return m_stage != Stage::Idle || !m_pending.isEmpty(); }
    QString status() const;
    QString error() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setValue(const QString &key, int value);
    Q_INVOKABLE void identify();

signals:
    void changed();

private:
    enum class Stage { Idle, SettlingWrite, Reading, Identifying };
    enum class Error { None, Write, Identify };
    struct Request {
        const Mv7::Setting *field;
        std::optional<int> value = std::nullopt;
    };

    void reset(Transport::Status status);
    void beginNext();
    void readCurrent();
    void receiveReport(const QByteArray &report);
    void receiveLine(const QByteArray &line);
    void finish(const QVariant &result = {});

    Transport &m_transport;
    Transport::Status m_status = Transport::Status::Missing;
    Stage m_stage = Stage::Idle;
    Error m_error = Error::None;
    QQueue<Request> m_pending;
    Request m_current{nullptr};
    QTimer m_timer;
    QByteArray m_partial;
    QVariantMap m_values;
};
