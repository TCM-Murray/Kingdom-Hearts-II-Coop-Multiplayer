#pragma once
// Roxas's battle voice for the Roxas body (Roxas branch, session R3; your pick B 2026-12-20): Prologue Roxas's voice
// file in voice bank 3, each line a Roxas body asks his own for its moment (none: silent). On by default;
// KH2COOP_ROXAS_VOICE=0 turns it off (his body then speaks with Sora's voice), KH2COOP_TEST_VOICE_MISSING=1 asks a
// missing file (the forced-failure case).

namespace kh2coop {

void RoxasVoiceInit();   // from OnInit
void RoxasVoiceFrame();  // from OnFrame while co-op is on

}  // namespace kh2coop
