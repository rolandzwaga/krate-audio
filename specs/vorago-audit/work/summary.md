Vorago has no critical finding, but 15 high and 48 medium ones, all confirmed, plus 25 low, of which 21 are confirmed and 4 plausible; another 21 low are unverified. Several basics of playing it do not work as the controls say: pitch, velocity, envelopes, held notes and several knobs.

**Pitch and bass**
- Every note is sharp, by 13 cents in the default patch and up to 71 in factory presets (VOR-013).
- Bloom children sound at unrelated pitches (VOR-001).
- The sub stays on a released note for up to a minute, then jumps (VOR-021), and with Sub Tracking under 100 % drones without any note (VOR-022).

**Playing and envelopes**
- Velocity does nothing (VOR-024).
- Releasing during the attack gets louder (VOR-023); late retriggers jump to full level (VOR-075); Growth swells only once per voice (VOR-026).
- A seed change, preset load or envelope-mode change can silence a held note (VOR-018, VOR-019).
- With all voices held, only the last key of a new chord sounds (VOR-009).

**Level and stereo**
- Neighbouring keys differ by up to 17 dB (VOR-012); the default patch and 9 presets nearly cancel in mono (VOR-014).
- Noise types differ by up to 58 dB (VOR-016); factory presets by 30 dB (VOR-065).

**Controls that do little, nothing or the wrong thing**
- Ecology Mix is mostly inaudible and nearly silences the voice at 100 % (VOR-010); Loop Gain has no audible effect (VOR-049).
- Bloom Depth and Cloud Mutation are overridden by the ecosystem; 0 is not off (VOR-006).
- Also: Darkness (VOR-062), Body Damping (VOR-063), noise Type on most slots (VOR-008), Envelope Release (VOR-025).

**Clicks, jumps and reverb**
- Tilt moves change bloom children by up to 50 dB (VOR-002).
- Space Freeze off zips and leaves noise (VOR-005); a project loaded with Freeze on has no late reverb (VOR-036).
- Body Mix, Pressure and removing the last sub tone click or burst (VOR-F101, VOR-F102, VOR-F103).

**CPU peaks**
Seed or preset changes and voice steals can overrun a 64-sample block (VOR-F201, VOR-F202).

**Not looked at:** No listening test was made and no editor was run. Many measurements used single DSP classes or one voice, not the full plugin, mostly at one sample rate. CPU peaks were timed on one Linux virtual machine. The reverb core was read only in part, and many unit tests were not read case by case. The 21 unverified findings, all low (among them VOR-084 to VOR-086, VOR-092, VOR-107, VOR-F104), have had no second check.
