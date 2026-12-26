/*
    Duotone: the pictures of a controller's buttons (GPL-3.0, same as melonDS). Duotone's docs/MENUS.md
    "Keys and buttons".

    One small PNG a button and kind of controller, pad-<xbox|ps|switch>-<button>.png (the buttons:
    KeyBindings::PadPictureNames), in <ROM dir>/../art/pads or the app bundle's assets/pads. They are
    optional: with none there a page writes the button's name instead.
*/
#ifndef PADPICTURES_H
#define PADPICTURES_H

#include <map>
#include <optional>
#include <string>
#include <vector>

#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QString>

#include "KeyBindings.h"

class PadPictures
{
public:
    void find(const std::string& romDir);      // looks for the folder, once for each ROM's until it is there
    bool any() const { return !folder.isEmpty(); }
    const QImage* of(KeyBindings::PadStyle style, const char* button) const;   // null: no such picture
    // A button's pictures (PadPictureNames) side by side from r's left, in the middle of its height, at a
    // whole size; column: each in as wide a place. How wide they are; 0: none drawn, write the name
    qreal paint(QPainter& p, const QRectF& r, KeyBindings::PadStyle style, const std::vector<const char*>& buttons, bool column = false) const;
    qreal width(qreal height, KeyBindings::PadStyle style, const std::vector<const char*>& buttons) const;   // ... in a row this high

private:
    static constexpr qreal Gap = 4;            // between two
    static qreal Scale(qreal height);
    QString folder;
    std::optional<std::string> looked;          // the ROM's folder it looked from last
    mutable std::map<QString, QImage> loaded;   // (a missing one: a null image, asked for once)
};

#endif
