# windows-speech-synthesis

[![Version](https://img.shields.io/badge/version-0.1.0-blue.svg)](https://github.com/Strg-Alt-Entf-0x00/windows-speech-synthesis)
[![License](https://img.shields.io/badge/license-PolyForm%20Noncommercial-blue.svg)](LICENSE)
[![CI](https://github.com/Strg-Alt-Entf-0x00/windows-speech-synthesis/actions/workflows/ci.yml/badge.svg)](https://github.com/Strg-Alt-Entf-0x00/windows-speech-synthesis/actions/workflows/ci.yml)
[![C++](https://img.shields.io/badge/C++-20-orange.svg)](https://isocpp.org/)

A C++20 library for local speech synthesis through Windows SAPI and the
Windows OneCore speech synthesis API. It uses voices installed in Windows and
does not download models or send speech text to a network service.

## Capabilities

- Enumerate installed SAPI and OneCore voices, including their engine and
  language tags.
- Select an enumerated voice by its identifier or use the SAPI system default.
- Start asynchronous playback, stop it, pause it, and resume it.
- Configure the speaking rate (`-10` to `10`) and volume (`0` to `100`).
- Synthesize 16-bit, mono PCM audio without playing it. SAPI returns audio at
  22,050 Hz; OneCore returns audio at the sample rate provided by Windows.
- Report Windows failures as `SpeechError` values with their `HRESULT`.

The component uses the active Windows default playback device for playback.
Voice availability and pronunciation depend on the voices installed on the
system. SAPI and OneCore are separate Windows voice engines; a voice is
identified together with its engine, even when both engines expose voices with
the same display name. The library does not provide voice cloning or
generative emotion prompting.
Use voice identifiers returned by `voices()` as opaque values; OneCore
identifiers include an engine qualifier.
SAPI uses its native `-10` to `10` rate scale.
For OneCore synthesis, the library sets `SpeechSynthesizerOptions.SpeakingRate`
directly to `2^(rate / 10)`, giving 0.5 for `-10`, 1.0 for `0`, and 2.0 for
`10`, relative to the selected voice's default. The SAPI and OneCore scales
cannot be assumed to produce identical duration or words-per-minute because
Windows documents OneCore's speaking rate as relative to the selected voice and
SAPI voices can have different defaults.
Speech text must be non-empty XML 1.0 text. Control characters other than tab,
line feed, and carriage return, embedded NUL characters, and incomplete or
invalid UTF-16 surrogate pairs are rejected consistently before either engine
is called.

## Generate listening probes

When examples are enabled, `windows_speech_synthesize_waves` enumerates the
installed voices and writes one PCM/WAVE file per voice:

```powershell
.\windows_speech_synthesize_waves.exe .\speech-wav-probes
```

The executable also writes `voices.csv` with the engine, display name,
language, sample rate, and sample count for every generated file.
With no output directory argument, probes are written to
`.data/speech-probes/latest`. This directory is generated local listening
data and is intentionally ignored by Git. Pass a named output directory for
comparisons that should remain separately organized, for example
`official-rate-0` or `german-sentences`.

## Requirements and build

- Windows 10 or later
- CMake 3.20 or later
- A C++20 compiler and Windows SDK

Run the canonical build, test, install, and installed-package consumer checks:

```powershell
.\build.ps1
```

The script builds the example and tests, stages the install, validates that a
separate CMake project can find and link the installed package, and writes a
timestamped UTF-8 build log.

The CMake switches `WINDOWS_SPEECH_BUILD_EXAMPLES`,
`WINDOWS_SPEECH_BUILD_TESTS`, and `WINDOWS_SPEECH_BUILD_MANUAL_TESTS` control
the example and test targets. The manual voice playback test is disabled by
default; opt in when building it with `.\build.ps1 -BuildManualTests`. It is
not registered with CTest or included in the installed package.
Automated tests require the standard CMake `BUILD_TESTING` option.

The build script accepts `-Configuration Release|Debug` and
`-Architecture x86|x64|arm64`. Generated build and package files remain in
ignored local output directories.

## CMake integration

For source-tree integration:

```cmake
add_subdirectory(path/to/windows-speech-synthesis)
target_link_libraries(your_target PRIVATE
    windows_speech_synthesis::windows_speech_synthesis)
```

For an installed package, configure your consumer with the installation prefix
in `CMAKE_PREFIX_PATH` and use:

```cmake
find_package(windows_speech_synthesis CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE
    windows_speech_synthesis::windows_speech_synthesis)
```

The installed target exports its C++20 requirement, include path, and Windows
system libraries.

## Quick start

```cpp
#include <windows_speech_synthesis/speech_synthesizer.hpp>

int main() {
    windows_speech_synthesis::SpeechSynthesizer speech;
    speech.set_rate(0);
    speech.speak(L"Speech synthesis is ready.");

    const auto audio = speech.synthesize_pcm16(L"This is returned as PCM.");
    return audio.monoSamples.empty() ? 1 : 0;
}
```

`speak()` starts asynchronous playback. The returned `PcmAudio` contains raw
mono samples and their sample rate, not a WAV file. `synthesize_pcm16()` is
synchronous and does not play the result. `VoiceInfo::engine` identifies
whether a voice is `VoiceEngine::Sapi` or `VoiceEngine::OneCore`.

## Threading and COM

Create, use, and destroy each `SpeechSynthesizer` on the same thread. Methods
check thread affinity and throw `SpeechError` with `RPC_E_WRONG_THREAD` on
cross-thread calls. The object is non-copyable and non-movable to preserve that
ownership rule. COM initialization performed by the component is balanced
after the component releases its COM and Windows Runtime objects.

## License

This project is distributed under the PolyForm Noncommercial License 1.0.0.
It is source-available with noncommercial permissions and is not an
OSI-approved open-source license. Commercial use requires separate permission
from the rights holder; see [LICENSE](./LICENSE).
