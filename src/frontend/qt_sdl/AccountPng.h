/*
    Duotone: a picture as the account's service takes one (GPL-3.0, same as melonDS). Duotone docs/ACCOUNT_SYNC.md: a PNG of
    at most 256 KB whose parts are only the picture's own (nothing written into it, not even how many dots an inch has).
*/
#ifndef ACCOUNTPNG_H
#define ACCOUNTPNG_H

#include <QByteArray>
#include <QImage>

namespace AccountPng
{
constexpr int Most = 128 * 1024;  // the service's limit too (PICTURE_MAX); the largest real card measured is 74 KB
QByteArray Of(const QImage& picture);           // {}: too large
QByteArray Bare(const QByteArray& png);         // only the parts the service takes; {}: not a PNG
}

#endif
