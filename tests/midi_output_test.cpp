#include "keykit_midi_output.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

using Message = std::vector<unsigned char>;
static std::vector<Message> sent;
static bool fail_send;

int rtmidi_out_send_message(RtMidiOutPtr device, const unsigned char *message, int length)
{
    if (length <= 0) std::abort();
    device->ok = !fail_send;
    if (fail_send) return -1;
    sent.emplace_back(message, message + length);
    return 0;
}

static void check(const Message &bytes, KeykitMidiOutputResult expected,
                  const std::vector<Message> &messages)
{
    RtMidiWrapper device{};
    device.ok = true;
    sent.clear();
    if (keykit_send_midi_buffer(&device, bytes.data(), static_cast<int>(bytes.size())) != expected
        || sent != messages) std::abort();
}

int main()
{
    // Holger's gs_nrpnctrl() emits this separate raw event. It has no status;
    // the old Windows parser sent length -1 to RtMidi, crashing on open ports.
    check({0x65, 0x7f, 0x64, 0x7f}, KEYKIT_MIDI_OUTPUT_NO_STATUS, {});
    check({0x65}, KEYKIT_MIDI_OUTPUT_NO_STATUS, {});
    check({}, KEYKIT_MIDI_OUTPUT_OK, {});

    // His per-channel NRPN event uses running status. Keep its channel and
    // restore the status for every individual call into RtMidi.
    check({0xbf, 0x63, 1, 0x62, 8, 6, 0}, KEYKIT_MIDI_OUTPUT_OK,
          {{0xbf, 0x63, 1}, {0xbf, 0x62, 8}, {0xbf, 6, 0}});
    check({0xc5, 27, 28, 0xd9, 64, 65}, KEYKIT_MIDI_OUTPUT_OK,
          {{0xc5, 27}, {0xc5, 28}, {0xd9, 64}, {0xd9, 65}});
    check({0xb3, 6, 1, 0xf8, 6, 2}, KEYKIT_MIDI_OUTPUT_OK,
          {{0xb3, 6, 1}, {0xf8}, {0xb3, 6, 2}});
    check({0xb3, 6, 1, 6}, KEYKIT_MIDI_OUTPUT_INCOMPLETE, {{0xb3, 6, 1}});
    check({0xb3, 6}, KEYKIT_MIDI_OUTPUT_INCOMPLETE, {});

    // GS SysEx remains intact, including when preceded by short messages.
    Message gs = {0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x10, 0x15, 0, 0x1b, 0xf7};
    check(gs, KEYKIT_MIDI_OUTPUT_OK, {gs});
    Message mixed = {0xb3, 6, 1};
    mixed.insert(mixed.end(), gs.begin(), gs.end());
    check(mixed, KEYKIT_MIDI_OUTPUT_OK, {{0xb3, 6, 1}, gs});

    // Running status must not leak between raw events.
    check({0xb0, 6, 0}, KEYKIT_MIDI_OUTPUT_OK, {{0xb0, 6, 0}});
    check({0x65, 0x7f, 0x64, 0x7f}, KEYKIT_MIDI_OUTPUT_NO_STATUS, {});
    fail_send = true;
    check({0xb0, 6, 0, 6, 1}, KEYKIT_MIDI_OUTPUT_ERROR, {});
    std::puts("MIDI output regression tests passed.");
}
