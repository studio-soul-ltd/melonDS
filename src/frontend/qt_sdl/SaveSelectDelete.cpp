/*
    Duotone: the save screen's question before it deletes a save (GPL-3.0, same as melonDS). SaveSelect.h; Duotone
    docs/UI_LOOK_BUILD.md, "The save screen".

    Today's look asks yes or no. In the new one the player writes the save's name (SaveDeleteWord.h): on a computer with
    its own keys, under the save's card; on a phone, and with a controller, on the keys that slide up (SlidingKeys.h),
    which have the question and its two answers on them then. doDelete() is the one way to the file, and asks again.
*/
#include <QDateTime>
#include <QFileInfo>
#include <QKeyEvent>

#include "SaveSelect.h"
#include "SaveSelectLook.h"
#include "PocketKeeper.h"
#include "TouchControls.h"

// The same save as when it was read: not one that was put in its place meanwhile (a synced folder, a copy by hand)
static bool Same(const SaveInfo& a, const SaveInfo& b)
{
    return a.exists == b.exists && a.valid == b.valid && a.name == b.name && a.saved == b.saved && a.hours == b.hours && a.minutes == b.minutes && a.money == b.money;
}

void SaveSelect::askDelete()
{
    saves[sel] = Read(saves[sel].path, sel + 1);   // (the question is about the file as it is now)
    update();
    if (!saves[sel].exists) return;
    confirming = true;
    confirmDelete = false;
    turnedAt.start();
    word = DeleteWord::For(saves[sel].valid ? saves[sel].name : QString(), writesOnKeys() ? DeleteWord::Keys::Ours : DeleteWord::Keys::Computer);
    openKeys();
}

void SaveSelect::keepSave()
{
    confirming = confirmDelete = false;
    turnedAt.start();
    update();
}

// "Delete": the save and its store files are renamed (<file>.deleted-<date>-<time>,
// PocketKeeper.h SaveFiles), so a slip can be undone by hand
void SaveSelect::doDelete()
{
    if (!confirming || (art && !word.written())) return;
    keepSave();   // (the question is over, whatever becomes of it)
    if (!Same(Read(saves[sel].path, sel + 1), saves[sel]))
    {
        notice = QString("Save %1 was changed meanwhile, so it wasn't deleted.").arg(sel + 1);
        reload();
        return;
    }
    const QString path = QString::fromStdString(saves[sel].path);
    const QString to = path + ".deleted-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    notice = SaveFiles::Rename(path.toStdString(), to.toStdString())
                 ? QString("Save %1 deleted (kept as %2).").arg(sel + 1).arg(QFileInfo(to).fileName())
                 : QString("Couldn't delete save %1.").arg(sel + 1);
    reload();
    update();
}

// ---- the name, written by hand (the new look) ------------------------------------------------------

bool SaveSelect::writesOnKeys() const { return keys.isOpen() || TouchControls::PhoneLayout() || onPad; }

void SaveSelect::wrote()
{
    confirmDelete = word.written();   // (the answer Enter gives: DELETE as soon as it can be)
    update();
}

void SaveSelect::openKeys()
{
    if (!writesName() || !writesOnKeys() || keys.isOpen()) return;
    SlidingKeys::Field f;
    f.text = [this] { return word.typed; };
    f.type = [this](const QString& s) { word.type(s[0]); wrote(); };
    f.erase = [this] { word.erase(); wrote(); };
    f.letters = word.isName ? SlidingKeys::Letters::Name : SlidingKeys::Letters::Code;
    f.most = int(word.word.size());
    f.rosa = saves[sel].valid && saves[sel].gender;
    f.asks = SlidingKeys::Question{[this] { return SaveLook::Asks(word, sel + 1, UiInks::White, true); }, "KEEP IT", "DELETE", [this] { return word.written(); },
                                   [this](bool go) { if (go) doDelete(); else keepSave(); }};
    keys.open(*art, f);
}

// Once a frame; true: the buttons are the question's
bool SaveSelect::deleteButtons(const AppButtons& b)
{
    if (art && keys.moves()) update();
    if (!writesName())
    {
        if (keys.isOpen()) keys.close();   // (hidden, or another look)
        return false;
    }
    // (a controller picked up meanwhile: its first press only brings the keys)
    if (keys.isOpen()) keys.buttons(b);
    else openKeys();
    return true;
}

// A computer's own keys. True: it was for the question
bool SaveSelect::deleteKey(const QKeyEvent& e)
{
    const int key = e.key();
    if ((e.modifiers() & (Qt::ControlModifier | Qt::AltModifier)) == Qt::ControlModifier) return false;   // (Ctrl + Alt writes signs on some keyboards)
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && (e.modifiers() & Qt::AltModifier)) return false;   // (Alt+Enter: the window's, full screen)
    if (e.isAutoRepeat() && key != Qt::Key_Backspace) return true;   // (the key that asked may still be down)
    if (keys.isOpen()) return keys.key(key, e.text());
    if (key == Qt::Key_Escape || key == Qt::Key_Back) keepSave();
    else if (key == Qt::Key_Return || key == Qt::Key_Enter) { if (confirmDelete) doDelete(); else keepSave(); }
    else if (key == Qt::Key_Left || key == Qt::Key_Right)
    {
        confirmDelete = word.written() && !confirmDelete;
        update();
    }
    else if (key == Qt::Key_Backspace || key == Qt::Key_Delete) { word.erase(); wrote(); }
    else if (!e.text().isEmpty() && e.text()[0].isPrint())
    {
        for (QChar c : e.text()) word.type(c);
        wrote();
    }
    else return false;
    return true;
}
