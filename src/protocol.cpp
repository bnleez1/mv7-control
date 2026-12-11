#include "protocol.h"

#include <QRegularExpression>

namespace Mv7 {

const QList<Setting> &settings() {
    // These are user-setting payloads from the MV7 protocol notes and DSP setting map.
    static const QList<Setting> table{
        {"gain", "inputGain", Format::Decibels, 0, 36, {}},
        {"micMute", "micMute", Format::Toggle, 0, 1, {}},
        {"headphones", "volume", Format::Decibels, -24, 0, {}},
        {"playbackMute", "audioMute", Format::Toggle, 0, 1, {}},
        {"firmware", "pkgVersion", Format::Version, 0, 0, {}},
        {"mix", "22", Format::Block, 0, 26, {
            "000020C5004026E7", "000020C4004026E7", "00004161004026E7",
            "00008274004026E7", "00010449004026E7", "00020756004026E7",
            "00040C37004026E7", "0005B7B1004026E7", "00081385004026E7",
            "000B6873004026E7", "00101D3F004026E7", "00144961004026E7",
            "00198A13004026E7", "002026F3004026E7", "002026F30032F52D",
            "002026F300287A27", "002026F3002026F3", "002026F30016C311",
            "002026F300101D3F", "002026F3000B6873", "002026F300081385",
            "002026F300040C37", "002026F300020756", "002026F300010449",
            "002026F300008274", "002026F300004161", "002026F3000020C5"}},
        {"eq", "31", Format::Block, 0, 3, {"00000000", "00000001", "00000002", "00000003"}},
        {"compressor", "19", Format::Block, 0, 3, {"00000000", "00000001", "00000002", "00000003"}},
        {"limiter", "1F", Format::Block, 0, 1, {"00000000", "00000001"}},
        {"autoGain", "21", Format::Block, 0, 3, {"009E250E", "2B9E252E", "339E252E", "3B9E252E"}},
        {"voicing", "34", Format::Block, 0, 6, {
            "00000000", "00000001", "00000002", "00000003", "00000004", "00000005", "00000006"}},
        {"liveMeter", "meterMode", Format::Toggle, 0, 1, {}},
        {"night", "dimMode", Format::Toggle, 0, 1, {}},
        {"lock", "lock", Format::Toggle, 0, 1, {}},
    };
    return table;
}

const Setting *setting(const QString &key) {
    for (const auto &field : settings()) {
        if (key == QLatin1String(field.key))
            return &field;
    }
    return nullptr;
}

QByteArray Setting::query() const {
    return format == Format::Block ? QByteArray("getBlock ") + wireName : QByteArray(wireName);
}

QByteArray Setting::write(int value) const {
    if (value < minimum || value > maximum || format == Format::Version)
        return {};
    if (format == Format::Block)
        return QByteArray("setBlock ") + wireName + ' ' + payloads.at(value);
    const QByteArray argument = format == Format::Toggle ? QByteArray(value ? "on" : "off")
                                                         : QByteArray::number(value);
    return QByteArray(wireName) + ' ' + argument;
}

QVariant Setting::decode(const QByteArray &line) const {
    if (format == Format::Block) {
        const auto parts = line.simplified().split(' ');
        if (parts.size() != 3 || parts[0].toLower() != "block")
            return {};
        bool validId = false;
        const auto id = parts[1].toUInt(&validId, 16);
        if (!validId || id != QByteArray(wireName).toUInt(nullptr, 16))
            return {};
        const auto hex = parts[2].toUpper();
        if (hex.size() != payloads.front().size() || QByteArray::fromHex(hex).toHex().toUpper() != hex)
            return {};
        const int index = payloads.indexOf(hex);
        // The setting exists even if the microphone has a value outside our preset table.
        return index;
    }

    const QByteArray prefix = QByteArray(wireName) + '=';
    if (!line.startsWith(prefix))
        return {};
    auto value = line.mid(prefix.size()).trimmed();
    if (format == Format::Toggle) {
        if (value.compare("on", Qt::CaseInsensitive) == 0)
            return 1;
        if (value.compare("off", Qt::CaseInsensitive) == 0)
            return 0;
        return {};
    }
    if (format == Format::Version) {
        static const QRegularExpression pattern("^[0-9]+(?:\\.[0-9]+){1,3}$");
        const QString version = QString::fromLatin1(value);
        return pattern.match(version).hasMatch() ? QVariant(version) : QVariant();
    }
    if (value.endsWith("dB"))
        value.chop(2);
    bool valid = false;
    const int number = value.toInt(&valid);
    return valid && number >= minimum && number <= maximum ? QVariant(number) : QVariant();
}

QByteArray outputReport(const QByteArray &command) {
    // Linux hidraw takes a leading zero report ID before the 64-byte payload.
    if (command.isEmpty() || command.size() > 63 || command.contains('\0'))
        return {};
    QByteArray report(65, '\0');
    report.replace(1, command.size(), command);
    return report;
}

}
