# windows-speech-synthesis

A C++20 library for local speech synthesis through the Windows Speech API
(SAPI). It uses speech voices installed in Windows and does not download
models or send speech text to a network service.

## Capabilities

- Enumerate installed Windows voices and their language tags.
- Select a voice by its SAPI token identifier or use the system default.
- Start asynchronous playback, stop it, pause it, and resume it.
- Configure SAPI's speaking rate (`-10` to `10`) and volume (`0` to `100`).
- Synthesize 16-bit, mono PCM audio at 22,050 Hz without playing it.
- Report Windows failures as `SpeechError` values with their `HRESULT`.

The component uses the active Windows default playback device for playback.
Voice availability and pronunciation depend on the voices installed on the
system. SAPI does not provide zero-shot voice cloning or generative emotion
prompting.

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

The CMake switches `WINDOWS_SPEECH_BUILD_EXAMPLES` and
`WINDOWS_SPEECH_BUILD_TESTS` control the example and tests. Tests require
the standard CMake `BUILD_TESTING` option.

The build script accepts `-Configuration Release|Debug` and
`-Architecture x86|x64|arm64`. Build output is written to
`.builds\<Configuration>-<Architecture>` and packages are written to
`.dist\<Configuration>-<Architecture>`.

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
synchronous and does not play the result.

## Threading and COM

Create, use, and destroy each `SpeechSynthesizer` on the same thread. Methods
check thread affinity and throw `SpeechError` with `RPC_E_WRONG_THREAD` on
cross-thread calls. The object is non-copyable and non-movable to preserve that
ownership rule. COM initialization performed by the component is balanced
before its COM interfaces are released.

## License

This project is distributed under the PolyForm Noncommercial License 1.0.0.
It is source-available with noncommercial permissions and is not an
OSI-approved open-source license. Commercial use requires separate permission
from the rights holder; see [LICENSE](./LICENSE).
