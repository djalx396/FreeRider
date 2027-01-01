# Ecosystem Bus (layout v1, file revision 2)

`EcoBus.h` is the one shared module every Ecosystem plug-in includes (first shipped in Free Rider v0.2).
Plug-ins built from the same layout version share one bus inside the DAW process, even though they are
separate binaries. 396 Core includes it, so every 396 plug-in is on the same bus as Free Rider.

- 24 channels (0 = off). Many senders per channel are summed, many listeners per channel.
- Revision 2: bus keys A B C D E V as keys 25-30, on the same memory layout. Revision-1 plug-ins (Free Rider
  v0.2) only read channels 1-24, so they ignore them; both revisions share one bus.
- Stereo audio at the session rate; each listener derives what it needs.
- Frames are stored at their timeline sample position (Ecosystem rule §2): a listener reads
  exactly the positions its own output corresponds to, never "the latest block".
- A listener never hears its own sender (no feedback).
- Global channel names, saved by every instance with the project; the most recent edit wins.
- Shared through process memory, located via an environment variable tagged with the
  process id. Nothing is left behind after the DAW quits. Plug-ins in a separate (bridged)
  process get their own bus.
- Revision 2 builds on Windows: compile `EcoBusWindows.cpp` once into the Windows build (396 Core does).
- Revision 2 clears a sender slot's ring when it is claimed or moved to another key. Before, a slot reused by
  another plug-in (or a send moved from 05 to 09) still held its old audio at the same timeline positions, so a
  listener that was late, for example on a looped section, heard that old audio instead of silence and was not
  told it was late. Revision-1 plug-ins keep the old behaviour; the two still work together.

Sender: `claim()` + `setChannel()` / `setKey()` + `heartbeat()` on the message thread (about 10-50 Hz),
`write(pos, L, R, n)` on the audio thread. Listener: `read(bus, key, pos, n, rate, selfId, L, R)`
on the audio thread; it reports how many senders it heard and how many frames were late.

Copy this folder unchanged into Ecosystem projects that don't use 396 Core (Free Rider takes revision 2 at its next
build; nothing changes for it on macOS).
