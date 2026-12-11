#include "backend.h"
#include "protocol.h"

Backend::Backend(Transport &transport, QObject *parent) : QObject(parent), m_transport(transport) {
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (m_stage == Stage::SettlingWrite)
            readCurrent();
        else
            finish();
    });
    connect(&transport, &Transport::reportReceived, this, &Backend::receiveReport);
    connect(&transport, &Transport::devicesChanged, this, [this] {
        if (!busy())
            refresh();
    });
    connect(&transport, &Transport::disconnected, this, [this] { reset(Transport::Status::Missing); });
}

QString Backend::status() const {
    switch (m_status) {
    case Transport::Status::Connected:
        if (m_values.isEmpty())
            return busy() ? tr("Reading microphone…") : tr("The microphone did not answer. Reconnect it and refresh.");
        return tr("Connected via USB");
    case Transport::Status::Permission:
        return tr("USB control needs permission. Install the bundled udev rule and reconnect the MV7.");
    case Transport::Status::Busy:
        return tr("Close the other instance of MV7 Control, then refresh.");
    case Transport::Status::Unavailable:
        return tr("The MV7 is detected, but its USB control interface is unavailable.");
    case Transport::Status::Multiple:
        return tr("Connect one original Shure MV7 at a time.");
    case Transport::Status::Missing:
        return tr("Connect your Shure MV7 by USB.");
    }
    return {};
}

QString Backend::error() const {
    switch (m_error) {
    case Error::Write: return tr("The microphone did not confirm the requested setting.");
    case Error::Identify: return tr("The microphone did not confirm the LED flash.");
    case Error::None: return {};
    }
    return {};
}

void Backend::reset(Transport::Status status) {
    m_timer.stop();
    m_status = status;
    m_stage = Stage::Idle;
    m_error = Error::None;
    m_pending.clear();
    m_current = {nullptr};
    m_values.clear();
    m_partial.clear();
    emit changed();
}

void Backend::refresh() {
    if (busy())
        return;
    reset(m_transport.connectDevice());
    if (!connected())
        return;
    for (const auto &field : Mv7::settings())
        m_pending.enqueue({&field});
    beginNext();
}

void Backend::setValue(const QString &key, int value) {
    const auto *field = Mv7::setting(key);
    if (!connected() || busy() || !field || field->write(value).isEmpty())
        return;
    const auto current = m_values.value(key);
    if (!current.isValid() || current.toInt() == value)
        return;

    m_error = Error::None;
    m_pending.enqueue({field, value});
    beginNext();
}

void Backend::identify() {
    if (!connected() || busy() || m_values.isEmpty())
        return;
    m_error = Error::None;
    m_stage = Stage::Identifying;
    if (!m_transport.send(Mv7::outputReport("identify"))) {
        finish();
        return;
    }
    m_timer.start(450);
    emit changed();
}

void Backend::beginNext() {
    if (m_pending.isEmpty())
        return;
    m_current = m_pending.dequeue();
    if (m_current.value) {
        m_stage = Stage::SettlingWrite;
        if (!m_transport.send(Mv7::outputReport(m_current.field->write(*m_current.value)))) {
            finish();
            return;
        }
        // Setters can also emit notifications. Let those arrive before asking for readback.
        m_timer.start(100);
        emit changed();
        return;
    }
    readCurrent();
}

void Backend::readCurrent() {
    m_stage = Stage::Reading;
    if (!m_transport.send(Mv7::outputReport(m_current.field->query()))) {
        finish();
        return;
    }
    m_timer.start(400);
    emit changed();
}

void Backend::receiveReport(const QByteArray &report) {
    const auto end = report.indexOf('\0');
    m_partial += end >= 0 ? report.left(end) : report;
    while (const auto endOfLine = m_partial.indexOf('\n') + 1) {
        const auto line = m_partial.left(endOfLine).trimmed();
        m_partial.remove(0, endOfLine);
        receiveLine(line);
    }
    // Short padded reports normally contain a complete line. Some firmware
    // replies omit the newline, so also parse a short trailing message.
    if (end >= 0 && end < 63 && !m_partial.isEmpty()) {
        receiveLine(m_partial.trimmed());
        m_partial.clear();
    } else if (m_partial.size() > 256) {
        m_partial.clear();
    }
}

void Backend::receiveLine(const QByteArray &line) {
    if (m_stage == Stage::Identifying && line == "OK") {
        finish(true);
        return;
    }
    for (const auto &field : Mv7::settings()) {
        const auto value = field.decode(line);
        if (!value.isValid())
            continue;
        const auto key = QString::fromLatin1(field.key);
        if (m_values.value(key) != value) {
            m_values.insert(key, value);
            emit changed();
        }
        if (m_stage == Stage::Reading && m_current.field == &field)
            finish(value);
        return;
    }
}

void Backend::finish(const QVariant &result) {
    m_timer.stop();
    if (m_stage == Stage::Identifying) {
        if (!result.isValid())
            m_error = Error::Identify;
    } else if (m_current.value && (!result.isValid() || result.toInt() != *m_current.value)) {
        m_error = Error::Write;
        if (!result.isValid() && m_stage == Stage::Reading)
            m_values.remove(QString::fromLatin1(m_current.field->key));
    }

    m_stage = Stage::Idle;
    m_current = {nullptr};
    if (!m_pending.isEmpty())
        QTimer::singleShot(0, this, &Backend::beginNext);
    emit changed();
}
