/*
    Duotone: the Xtransceiver in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved pictures: the mock-ups' groupC/gad2-xtrans*.

    The paint alone. MenuXtransceiver.cpp keeps the data, the input and the state and says here what to show;
    what can be tapped goes to the page: "xtr.page" and in it "xtr.contact.<row>", "xtr.video" (the players'
    own chat, which is gone), "xtr.call", "xtr.game", "xtr.back"; on an incoming call only "xtr.answer".
*/
#ifndef MENUXTRANSCEIVERLOOK_H
#define MENUXTRANSCEIVERLOOK_H

#include <vector>

#include "UiPage.h"
#include "UiPrompts.h"

namespace XtransceiverLook
{
enum class Face { None, Juniper, Hugh, Cheren, Bianca, Mom, Audio };   // Audio: who calls without a picture

struct View
{
    bool incoming = false;                // a story's call: the device alone, and nothing below matters
    std::vector<QString> contacts;
    int picked = -1;
    Face face = Face::None;               // on the device's screen; None: static
    QString name, role, about;            // the one picked
    QString says;                         // instead of them: what happened, what can't be
};

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips);
}

#endif
