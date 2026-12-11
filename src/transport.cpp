#include "transport.h"

#include <QSocketNotifier>
#include <QStringList>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <libudev.h>
#include <linux/hidraw.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {

bool isMv7Control(udev_device *device) {
    auto *interface = udev_device_get_parent_with_subsystem_devtype(device, "usb", "usb_interface");
    auto *usb = udev_device_get_parent_with_subsystem_devtype(device, "usb", "usb_device");
    return interface && usb &&
           QByteArray(udev_device_get_sysattr_value(interface, "bInterfaceNumber")) == "03" &&
           QByteArray(udev_device_get_sysattr_value(usb, "idVendor")) == "14ed" &&
           QByteArray(udev_device_get_sysattr_value(usb, "idProduct")) == "1012";
}

bool isControlDescriptor(int fd) {
    hidraw_devinfo info{};
    if (ioctl(fd, HIDIOCGRAWINFO, &info) < 0 || info.vendor != 0x14ed || info.product != 0x1012)
        return false;
    hidraw_report_descriptor descriptor{};
    int size = 0;
    if (ioctl(fd, HIDIOCGRDESCSIZE, &size) < 0 || size < 5 || size > HID_MAX_DESCRIPTOR_SIZE)
        return false;
    descriptor.size = size;
    constexpr unsigned char usage[] = {0x06, 0x00, 0xff, 0x09, 0x01};
    return ioctl(fd, HIDIOCGRDESC, &descriptor) == 0 &&
           std::memcmp(descriptor.value, usage, sizeof usage) == 0;
}

}

HidTransport::HidTransport(QObject *parent) : Transport(parent), m_udev(udev_new()) {
    if (!m_udev)
        return;
    m_monitor = udev_monitor_new_from_netlink(m_udev, "udev");
    if (!m_monitor || udev_monitor_filter_add_match_subsystem_devtype(m_monitor, "hidraw", nullptr) < 0 ||
        udev_monitor_enable_receiving(m_monitor) < 0)
        return;
    auto *notifier = new QSocketNotifier(udev_monitor_get_fd(m_monitor), QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this] {
        while (auto *device = udev_monitor_receive_device(m_monitor)) {
            const QByteArray action(udev_device_get_action(device));
            bool changed = (action == "add" || action == "change") && isMv7Control(device);
            udev_device_unref(device);
            if (changed)
                emit devicesChanged();
        }
    });
}

HidTransport::~HidTransport() {
    closeDevice();
    udev_monitor_unref(m_monitor);
    udev_unref(m_udev);
}

Transport::Status HidTransport::connectDevice() {
    if (!m_udev)
        return Status::Unavailable;
    auto *scan = udev_enumerate_new(m_udev);
    if (!scan)
        return Status::Unavailable;
    udev_enumerate_add_match_subsystem(scan, "hidraw");
    const int result = udev_enumerate_scan_devices(scan);
    QList<QByteArray> nodes;
    udev_list_entry *entry;
    udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(scan)) {
        auto *device = udev_device_new_from_syspath(m_udev, udev_list_entry_get_name(entry));
        if (device && isMv7Control(device))
            nodes.append(QByteArray(udev_device_get_devnode(device)));
        udev_device_unref(device);
    }
    udev_enumerate_unref(scan);
    if (result < 0 || nodes.size() != 1) {
        closeDevice();
        if (result < 0)
            return Status::Unavailable;
        return nodes.isEmpty() ? Status::Missing : Status::Multiple;
    }
    if (m_fd >= 0)
        return Status::Connected;

    m_fd = open(nodes.front().constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (m_fd < 0)
        return errno == EACCES || errno == EPERM ? Status::Permission : Status::Unavailable;
    if (flock(m_fd, LOCK_EX | LOCK_NB) < 0) {
        const auto status = errno == EWOULDBLOCK ? Status::Busy : Status::Unavailable;
        closeDevice();
        return status;
    }
    if (!isControlDescriptor(m_fd)) {
        closeDevice();
        return Status::Unavailable;
    }

    m_deviceNotifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_deviceNotifier, &QSocketNotifier::activated, this, &HidTransport::receive);
    return Status::Connected;
}

bool HidTransport::send(const QByteArray &report) {
    if (m_fd < 0 || report.size() != 65)
        return false;
    ssize_t count;
    do {
        count = write(m_fd, report.constData(), report.size());
    } while (count < 0 && errno == EINTR);
    return count == report.size();
}

void HidTransport::receive() {
    char report[64];
    // Bound the work per activation so device traffic can't starve the window.
    for (int i = 0; m_fd >= 0 && i < 32; ++i) {
        const auto count = read(m_fd, report, sizeof report);
        if (count > 0) {
            emit reportReceived(QByteArray(report, count));
        } else if (count < 0 && errno == EAGAIN) {
            return;
        } else if (count == 0 || errno != EINTR) {
            closeDevice();
            emit disconnected();
        }
    }
}

void HidTransport::closeDevice() {
    if (m_deviceNotifier) {
        m_deviceNotifier->setEnabled(false);
        m_deviceNotifier->deleteLater();
        m_deviceNotifier = nullptr;
    }
    if (m_fd >= 0)
        close(m_fd);
    m_fd = -1;
}
