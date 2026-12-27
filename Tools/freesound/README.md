# Freesound (CC0 only) for Roomtone Instruments
Needs a Freesound API key in a file (`client_id=...` and `api_key=...` lines; FREESOUND_FILE, default ~/freesound.txt).
1. `find_packs.py` / `pack_details.py`: search for CC0 packs of single notes (note names in the file names) -> packs.json
2. `download.py`: the chosen sets as `<midi>_v<layer>_rr<take>.flac` + credits.json (high-quality previews)
3. `find_kits.py` / `download_kits.py`: CC0 drum kit packs (one-shots)
Then `Tools/build_roomtone_instruments.py`, `Tools/build_roomtone_kits.py`, and `build_roomtone_instruments.py --finish`.
Only sounds whose license is CC0 are kept; each set's notes are checked against their names before it's used.
