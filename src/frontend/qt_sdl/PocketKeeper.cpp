/*
    Duotone: the Pocket Dimension's store file beside each save (PocketKeeper.h).
*/
#include "PocketKeeper.h"

#include <cstdio>
#include <QJsonArray>
#include <QJsonDocument>

#include "duo_engine.h"

using namespace melonDS;

namespace
{
// A string the engine library returned, as JSON (freed here).
QJsonObject TakeJson(char* s)
{
    if (!s) return {};
    const QJsonObject o = QJsonDocument::fromJson(QByteArray(s)).object();
    duo_string_free(s);
    return o;
}

QString LastError()
{
    return QString::fromUtf8(duo_last_error());
}
}

namespace SaveFiles
{
bool Rename(const std::string& from, const std::string& to, QString* error)
{
    if (duo_pocket_rename_save(from.c_str(), to.c_str()) == 0) return true;
    if (error) *error = LastError();
    return false;
}
}

PocketKeeper::~PocketKeeper()
{
    close();
}

void PocketKeeper::open(const std::string& sav, const u8* bytes, size_t len)
{
    close();
    handle = duo_pocket_open(sav.c_str(), bytes, bytes ? len : 0);
    if (!handle)
    {
        fprintf(stderr, "Duotone: the store file of %s wasn't opened: %s\n", sav.c_str(), duo_last_error());
        return;
    }
    logOpened("opened");
}

void PocketKeeper::retarget(const std::string& sav)
{
    if (handle) duo_pocket_retarget(handle, sav.c_str());
}

bool PocketKeeper::importFrom(const std::string& from, const u8* bytes, size_t len)
{
    if (!handle) return false;
    if (duo_pocket_import(handle, from.c_str(), bytes, bytes ? len : 0) != 0)
    {
        fprintf(stderr, "Duotone: the store of %s didn't come with it: %s\n", from.c_str(), duo_last_error());
        return false;
    }
    logOpened("imported");
    return true;
}

bool PocketKeeper::commit(u32 trainer, DuoPocketTie* tie)
{
    if (!handle) return false;
    if (duo_pocket_commit(handle, trainer, tie) != 0)
    {
        fprintf(stderr, "Duotone: the store file wasn't written: %s\n", duo_last_error());
        return false;
    }
    return true;
}

void PocketKeeper::close()
{
    duo_pocket_free(handle);
    handle = nullptr;
}

QJsonObject PocketKeeper::info() const
{
    return handle ? TakeJson(duo_pocket_info(handle)) : QJsonObject{};
}

// One line for the log (and the debug report): where the store came from, and anything kept
// aside or refused.
void PocketKeeper::logOpened(const char* how) const
{
    const QJsonObject i = info();
    fprintf(stderr, "Duotone: store file %s (%s): from %s, save %s, generation %d, %d Pokemon%s%s\n",
            i["files"].toObject()["pocket"].toString().toUtf8().constData(), how,
            i["from"].toString().toUtf8().constData(), i["save"].toString().toUtf8().constData(),
            i["generation"].toInt(), i["pokemon"].toInt(),
            i["kept"].toArray().isEmpty() ? "" : QString(", %1 file(s) kept aside").arg(i["kept"].toArray().size()).toUtf8().constData(),
            i["refused"].isString() ? (", writes refused: " + i["refused"].toString()).toUtf8().constData() : "");
}

QString PocketKeeper::control(const QJsonObject& c, QJsonObject& out)
{
    if (!handle) return "no store open (no game loaded)";
    const QString what = c["do"].toString("info");
    if (what == "commit")
    {
        if (!c.contains("trainer")) return "commit needs the game's trainer (trainer + secret ID, save +0x19414)";
        DuoPocketTie tie{};
        if (!commit(u32(c["trainer"].toDouble()), &tie)) return "not written: " + LastError();
        out["tie"] = QJsonObject{{"generation", double(tie.generation)}, {"pokemon", double(tie.pokemon)},
                                 {"hash", QString::fromLatin1(QByteArray((const char*)tie.hash, 16).toHex())}};
    }
    else if (what != "info")
        return "unknown pocket action (info, commit)";
    out["info"] = info();
    return "";
}
