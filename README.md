# Roomtone Studio (working name)

A music studio laid out and working like BandLab's Studio, with its own look, sounds and code. Stand-alone app for
Windows, macOS and iPad. See docs/SPEC.md for the full plan.

Built on Tracktion Engine (GPLv3 or commercial) and JUCE (AGPLv3 or commercial). Personal use under the open-source
licences is fine; selling a closed-source product needs commercial licences for both.

Build: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build` (downloads JUCE and Tracktion Engine),
then run `roomtone_engine_check` (renders a short song headless and checks the mix).

## Support Roomtone

Roomtone is free. If it helps your music, you can support its development at
**[buymeacoffee.com/gcda3rd](https://buymeacoffee.com/gcda3rd)**. Donations are optional and never unlock
anything: every feature stays free for everyone.


## Roomtone Sounds

Roomtone's own set of sampled instruments and 74 presets (grand and upright pianos, organs, saxophones, recorder,
ocarina, harmonica, trombone, muted trumpet and horn, upright and electric basses, folk harp, strumstick, mbira, and
jazz, rock and metal drum kits). They come as two zips, Roomtone-Sounds-Part1.zip and Part2.zip: put them in
Documents/Roomtone (or next to Roomtone, or in Downloads) and Roomtone unpacks them by itself; after a restart the
sounds are at the top of the sounds list. Every recording is free to share: CC0/public domain, or CC-BY (Salamander
Grand Piano; the DrumGizmo rock and metal kits). Roomtone Sounds/CREDITS.md lists every source and license.

Built with `Tools/build_roomtone_sounds.py` (pitched instruments through Blenda's library builder; drum kits
rendered through their own SFZ programs with sfizz), `Tools/fix_loop_seams.py`, Blenda's tuning passes,
`Tools/make_roomtone_presets.py` and Blenda's `level_presets.py`.

## Licences of what's inside
Roomtone (GPLv3) uses JUCE and Tracktion Engine (GPLv3 or commercial) Blenda's engine and sounds, and Lyricore's pitch corrector (both AGPLv3, same author). As a combined work Roomtone's builds are distributed under AGPLv3.

Windows builds include ASIO support using Steinberg's ASIO SDK under its GPLv3 licence. ASIO is a trademark of Steinberg Media Technologies GmbH.

The interface font is Inter (SIL Open Font License 1.1, App/Resources/Fonts/Inter-LICENSE.txt). Blenda's and Lyricore's desktop editions are built in from their repositories (AGPLv3).
