/*
    Duotone: every line of words that `paint` writes, for a look's tests (GPL-3.0, same as melonDS).
*/
#ifndef WORDSWRITTEN_H
#define WORDSWRITTEN_H

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

#include "MenuPictures.h"
#include "TextAudit.h"

template <typename Paint> QStringList wordsWritten(const Paint& paint)
{
    MenuPictures::ClearThisThread();   // (a kept piece writes nothing)
    QJsonArray texts, targets;
    {
        const TextAudit listening(texts, targets);
        paint();
    }
    QStringList all;
    for (const QJsonValue& text : texts) all << text["t"].toString();
    return all;
}

#endif
