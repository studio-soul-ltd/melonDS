/*
    Duotone: the engine library's strings, taken (GPL-3.0, same as melonDS). The library hands back
    strings the caller frees with duo_string_free (engine/capi/include/duo_engine.h) and keeps its
    last error for duo_last_error; these turn them into Qt's, freeing each once.
*/
#ifndef DUOSTRINGS_H
#define DUOSTRINGS_H

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include "duo_engine.h"

// the library's string (freed here); empty for NULL
inline QByteArray DuoTake(char* s)
{
    if (!s) return QByteArray();
    QByteArray b(s);
    duo_string_free(s);
    return b;
}

// the library's string as a JSON object (freed here); empty for NULL or other JSON
inline QJsonObject DuoTakeJson(char* s)
{
    return QJsonDocument::fromJson(DuoTake(s)).object();
}

// the library's last error ("unknown" when it has none)
inline QString DuoLastError()
{
    const char* e = duo_last_error();
    return e ? QString::fromUtf8(e) : QString("unknown");
}

#endif
