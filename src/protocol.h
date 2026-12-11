#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QVariant>

namespace Mv7 {

enum class Format { Decibels, Toggle, Version, Block };

struct Setting {
    const char *key;
    const char *wireName;
    Format format;
    int minimum = 0;
    int maximum = 0;
    QList<QByteArray> payloads;

    QByteArray query() const;
    QByteArray write(int value) const;
    QVariant decode(const QByteArray &line) const;
};

const QList<Setting> &settings();
const Setting *setting(const QString &key);
QByteArray outputReport(const QByteArray &command);

}
