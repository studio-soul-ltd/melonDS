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
#include <string>

#include <QImage>
#include <QString>

#include "KeyBindings.h"

class PadPictures
{
public:
    void find(const std::string& romDir);      // looks for the folder (the first time it is there, for good)
    bool any() const { return !folder.isEmpty(); }
    const QImage* of(KeyBindings::PadStyle style, const char* button) const;   // null: no such picture

private:
    QString folder;
    mutable std::map<QString, QImage> loaded;   // (a missing one: a null image, asked for once)
};

#endif
