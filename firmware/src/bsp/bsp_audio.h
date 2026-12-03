#pragma once

#include <stdint.h>

namespace bsp {

enum class ChimeType : uint8_t {
    None      = 0,
    TurnDing  = 1,  // Crisp two-tone ascending chime before turn
    CameraAlert = 2, // Urgent double-beep for speed camera / overspeed
    Arrived   = 3,  // Pleasant three-note arrival arpeggio
    Connected = 4,  // Subtle single confirmation pip
};

bool audioInit();
void audioSetEnabled(bool enabled);
bool audioIsEnabled();
void audioSetVolume(uint8_t percent);
uint8_t audioGetVolume();
void audioPlayChime(ChimeType type);

}  // namespace bsp
