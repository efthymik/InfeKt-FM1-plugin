/* SPDX-License-Identifier: AGPL-3.0-only */
/* Ideal/live magnitude response for the FILTER 1 / FILTER 2 selector scopes.
 * It follows the engine's cutoff-Hz and resonance-Q laws at the 44.1 kHz
 * engine rate; the analogue ladder modes use a linearised small-signal
 * approximation (the real ladder saturates). */
#pragma once

namespace infekt::gui {

struct FilterResponseParams {
    int mode = 0;              /* 0 LP, 1 HP, 2 BP, 3 BS, 4 MUTE, 5 ANALOG 2, 6 BYPASS, 7 ANALOG 4 */
    float cutoff = 64.0f;      /* cutoff steps 0..127 */
    float resonance = 0.0f;    /* resonance 0..127 */
    bool plainSvf = false;     /* filter 2 when filter 1 is in an analogue mode */
};

/* The linked-cutoff offset law (synth.c link_off): offset in cutoff steps
 * for the bipolar CUTOFF 2 control's value minus 64. */
float filterLinkOffset(float offsetSteps);

/* Magnitude response in dB at freqHz. */
float filterResponseDb(const FilterResponseParams& params, float freqHz);

} // namespace infekt::gui
