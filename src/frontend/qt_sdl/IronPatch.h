// Duotone: the game made on the device from the player's own Pokemon Black 2 (US) and the BPS
// patch bundled with the app (tools/make_patch.py writes it, tools/bps.py documents the format).
#pragma once

#include <QString>

namespace IronPatch
{

// Apply a BPS patch: `patch` to `source`, written to `out`. Checks the patch's own checksum, that
// `source` is the game it was made for (size and CRC32) and the result's CRC32. False with a
// message for the player in `error` otherwise; `out` is then left alone.
bool Apply(const QString& source, const QString& patch, const QString& out, QString* error);

// The CRC32 of the clean game a patch expects (0 when it isn't a BPS patch).
quint32 SourceCrc(const QString& patch);

// The patch's own CRC32 (its last 4 bytes): which patch made a game (0 when unreadable).
quint32 PatchCrc(const QString& patch);

}
