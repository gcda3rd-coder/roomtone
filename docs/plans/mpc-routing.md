# MPC One Gen 2 <-> Roomtone routing (not started)

Asked for by the user on 2026-12-28. Done on 2026-12-31: Menu > MPC (follow its clock, use it as the sound card, setup steps). MIDI channel per track added 2026-12-31 (Menu > MPC > One MIDI channel per track; track menu > MIDI channel).

- Hardware: Akai MPC One Gen 2 (MPC OS 3.11), connected to the PC by USB.
- Both directions of sound:
  - MPC pads/keys play Roomtone's sounds and the user's VSTs (MPC MIDI -> the selected / armed Roomtone instrument track).
  - The MPC's own sounds play and record in Roomtone (MPC audio as a Roomtone input).
  - Possibly two separate setups ("scripts"): one for each direction.
- Tempo: the MPC leads (Roomtone follows MIDI clock / start-stop from the MPC).
- Approach: Roomtone recognises the MPC when plugged in and sets the routing itself. MPC OS has no official
  routing scripts; the MPC Plugin SDK (3.10.1+) is only for instrument/effect plug-ins inside MPC OS.
