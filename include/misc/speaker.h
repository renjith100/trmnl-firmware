#pragma once

#include <api_types.h>
#include <stddef.h>
#include <stdint.h>

/// One note of a sound: a pitch for a length of time. hz = 0 is a pause.
using SpeakerNote = ApiSoundNote;

/// Safety limits, so a bad list can never beep for long.
constexpr size_t SPEAKER_MAX_NOTES = API_SOUND_MAX_NOTES;
constexpr uint32_t SPEAKER_MAX_TOTAL_MS = 2000;

/// Plays the notes through the board's speaker, then switches the sound chip
/// and amplifier off again. Does nothing on boards without a speaker.
void speaker_play(const SpeakerNote *notes, size_t count);
