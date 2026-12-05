#pragma once

#include <stddef.h>
#include <stdint.h>

/// One note of a sound: a pitch for a length of time. hz = 0 is a pause.
struct SpeakerNote {
  uint16_t hz;
  uint16_t ms;
};

/// Safety limits, so a bad list can never beep for long.
constexpr size_t SPEAKER_MAX_NOTES = 8;
constexpr uint32_t SPEAKER_MAX_TOTAL_MS = 2000;

/// Plays the notes through the board's speaker, then switches the sound chip
/// and amplifier off again. Does nothing on boards without a speaker.
void speaker_play(const SpeakerNote *notes, size_t count);
