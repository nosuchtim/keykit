#ifndef KEYKIT_MIDI_OUTPUT_H
#define KEYKIT_MIDI_OUTPUT_H

#include "cpp/rtmidi_c.h"

enum KeykitMidiOutputResult {
    KEYKIT_MIDI_OUTPUT_OK,
    KEYKIT_MIDI_OUTPUT_NO_STATUS,
    KEYKIT_MIDI_OUTPUT_INCOMPLETE,
    KEYKIT_MIDI_OUTPUT_ERROR
};

/* Running status is supported within one KeyKit raw MIDI event only.
 * RtMidi requires an explicit status on each short message we pass to it. */
static enum KeykitMidiOutputResult
keykit_send_midi_buffer(RtMidiOutPtr device, const unsigned char *bytes, int size)
{
    int offset = 0;
    unsigned char running = 0;
    while (offset < size) {
        const unsigned char *message = bytes + offset;
        unsigned char first = message[0];
        int omitted = first < 0x80;
        unsigned char status = omitted ? running : first;
        unsigned char expanded[3];
        int length = 0, consumed;

        /* Without this check an orphan data byte produced length -1, which
         * RtMidi converted to a huge unsigned size and read past the buffer. */
        if (omitted && !running) return KEYKIT_MIDI_OUTPUT_NO_STATUS;
        switch (status & 0xf0) {
        case 0x80: case 0x90: case 0xa0: case 0xb0: case 0xe0:
            length = 3;
            break;
        case 0xc0: case 0xd0:
            length = 2;
            break;
        }
        if (status >= 0xf8) length = 1;
        if (!omitted) {
            if (status < 0xf0) running = status;
            else if (status < 0xf8) running = 0;
        }
        if (!length) {
            /* Preserve raw SysEx and system-message spans, but
             * send only the bytes remaining after any preceding messages. */
            length = size - offset;
            consumed = length;
        } else {
            consumed = length - omitted;
            if (size - offset < consumed) return KEYKIT_MIDI_OUTPUT_INCOMPLETE;
            if (omitted) {
                int i;
                expanded[0] = running;
                for (i = 1; i < length; ++i) expanded[i] = message[i - 1];
                message = expanded;
            }
        }
        if (rtmidi_out_send_message(device, message, length) != 0 || !device->ok)
            return KEYKIT_MIDI_OUTPUT_ERROR;
        offset += consumed;
    }
    return KEYKIT_MIDI_OUTPUT_OK;
}

#endif
