/*
    Duotone Android build: no AAC decoder (faad2 isn't built for Android). AAC is only used
    by DSi software through the DSi DSP; Pokemon Black 2 runs in DS mode. GPL-3.0, as melonDS.
*/

#include "Platform.h"

namespace melonDS::Platform
{
struct AACDecoder {};
AACDecoder* AAC_Init() { return nullptr; }
void AAC_DeInit(AACDecoder* dec) { delete dec; }
bool AAC_Configure(AACDecoder*, int, int) { return false; }
bool AAC_DecodeFrame(AACDecoder*, const void*, int, void*, int) { return false; }
}
