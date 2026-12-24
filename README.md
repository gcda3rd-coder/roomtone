# Roomtone Studio (working name)

A music studio laid out and working like BandLab's Studio, with its own look, sounds and code. Desktop (Windows,
macOS) and iPad, effects also as VST3 / AU / AUv3 plug-ins. See docs/SPEC.md for the full plan.

Built on Tracktion Engine (GPLv3 or commercial) and JUCE (AGPLv3 or commercial). Personal use under the open-source
licences is fine; selling a closed-source product needs commercial licences for both.

Build: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build` (downloads JUCE and Tracktion Engine),
then run `roomtone_engine_check` (renders a short song headless and checks the mix).
