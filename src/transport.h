#pragma once

#include <QByteArray>
#include <QObject>

class QSocketNotifier;
struct udev;
struct udev_monitor;

class Transport : public QObject {
    Q_OBJECT

public:
    enum class Status { Missing, Connected, Permission, Busy, Unavailable, Multiple };
    explicit Transport(QObject *parent = nullptr) : QObject(parent) {}
    virtual Status connectDevice() = 0;
    virtual bool send(const QByteArray &report) = 0;

signals:
    void devicesChanged();
    void disconnected();
    void reportReceived(const QByteArray &report);
};

class HidTransport final : public Transport {
public:
    explicit HidTransport(QObject *parent = nullptr);
    ~HidTransport() override;
    Status connectDevice() override;
    bool send(const QByteArray &report) override;

private:
    void receive();
    void closeDevice();

    udev *m_udev = nullptr;
    udev_monitor *m_monitor = nullptr;
    QSocketNotifier *m_deviceNotifier = nullptr;
    int m_fd = -1;
};
