/*
    Duotone: the pictures of a controller's buttons (GPL-3.0, same as melonDS). PadPictures.h.
*/
#include "PadPictures.h"

#include <QFileInfo>
#include <QStringList>

#include "FirstStart.h"

void PadPictures::find(const std::string& romDir)
{
    if (any()) return;
    QStringList tries;
#ifndef IRON_RELEASE
    if (qEnvironmentVariableIsSet("IRON_PAD_PICTURES")) tries << qEnvironmentVariable("IRON_PAD_PICTURES");   // (tests)
#endif
    tries << QString::fromStdString(romDir) + "/../art/pads" << FirstStart::BundleDir() + "/assets/pads";
    for (const QString& t : tries)
        if (QFileInfo::exists(t + "/pad-xbox-a.png")) { folder = t; return; }
}

const QImage* PadPictures::of(KeyBindings::PadStyle style, const char* button) const
{
    if (!any()) return nullptr;
    static const char* const kinds[KeyBindings::PadStyles] = {"xbox", "ps", "switch"};
    const QString name = QString("pad-%1-%2.png").arg(kinds[int(style)], button);
    auto it = loaded.find(name);
    if (it == loaded.end()) it = loaded.emplace(name, QImage(folder + "/" + name)).first;
    return it->second.isNull() ? nullptr : &it->second;
}
