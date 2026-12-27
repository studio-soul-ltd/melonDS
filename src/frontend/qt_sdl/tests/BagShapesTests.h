/*
    Duotone: what the tests of the pages built from BagShapes share (the Bag's, the Shop's; GPL-3.0, same as
    melonDS): items' pictures, the ROM's parts when there is one, the prompts, counting what is checked.
    A test includes it once; it stands in for GameData's own pictures.
*/
#ifndef BAGSHAPESTESTS_H
#define BAGSHAPESTESTS_H

#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include <QImage>
#include <QPainter>

#include "GameData.h"
#include "MenuBagShapes.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return false; }   // (UiPrompts asks)

namespace
{
// a picture of the mock-ups', or a plain one of ours: a colour for each name, so another one looks different
QImage fromMockups(const QString& name, QSize size)
{
    static std::map<QString, QImage> kept;   // (one picture has one cacheKey, as GameData's)
    QImage& img = kept[name];
    if (!img.isNull()) return img;
    if (const QString art = qEnvironmentVariable("DUO_MOCKUPS"); !art.isEmpty()) img = QImage(art + "/a-items/" + name + ".png");
    if (!img.isNull()) return img;
    img = QImage(size, QImage::Format_ARGB32);
    img.fill(0);
    QPainter(&img).fillRect(QRect(QPoint(), size).adjusted(4, 4, -4, -4), QColor::fromHsv(qChecksum(name.toUtf8()) % 360, 170, 230));
    return img;
}
[[maybe_unused]] QImage item(int id) { return fromMockups(QString::number(id), QSize(24, 24)); }
}

QImage GameData::TypeIcon(int type) { return fromMockups(QString("type_%1").arg(type), QSize(32, 16)); }
QImage GameData::CategoryIcon(const QString& category) { return fromMockups("cat_" + category, QSize(32, 16)); }

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what.c_str());
}

const RomArt& art()
{
    static const RomArt a(qEnvironmentVariable("DUO_ROM", "/no/such.nds"));
    return a;
}

UiPrompts prompts(const std::vector<UiPrompt>& list)
{
    return UiPrompts([](int action) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), {}, false, action); }, list);
}

QRect changed(const QImage& a, const QImage& b)
{
    QRect r;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
    return r;
}
}

#endif
