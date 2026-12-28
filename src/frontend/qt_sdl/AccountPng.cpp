/*
    Duotone: a picture as the account's service takes one (see AccountPng.h). GPL-3.0, like melonDS.
*/
#include "AccountPng.h"

#include <initializer_list>

#include <QBuffer>
#include <QtEndian>

QByteArray AccountPng::Bare(const QByteArray& png)
{
    const QByteArray sign = QByteArray::fromHex("89504e470d0a1a0a");
    if (!png.startsWith(sign)) return {};
    QByteArray bare = sign;
    for (qsizetype at = sign.size(); at + 12 <= png.size();)
    {
        const qint64 whole = 12 + qint64(qFromBigEndian<quint32>(png.constData() + at));   // its length, its name, what it holds, its sum
        if (at + whole > png.size()) return {};
        const QByteArray name = png.mid(at + 4, 4);
        for (const char* kept : {"IHDR", "PLTE", "tRNS", "IDAT", "IEND"})
            if (name == kept) bare += png.mid(at, whole);
        if (name == "IEND") return bare;
        at += whole;
    }
    return {};
}

QByteArray AccountPng::Of(const QImage& picture)
{
    QByteArray png;
    QBuffer into(&png);
    into.open(QIODevice::WriteOnly);
    if (!picture.convertToFormat(QImage::Format_RGB888).save(&into, "PNG")) return {};
    png = Bare(png);
    return png.size() <= Most ? png : QByteArray();
}
