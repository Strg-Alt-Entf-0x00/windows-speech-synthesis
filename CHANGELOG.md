# Changelog

## Unreleased

- Make the interactive voice playback test opt-in by default and add an
  explicit `build.ps1 -BuildManualTests` switch. The manual executable remains
  outside CTest and installed packages.
- Enumerate and synthesize with both SAPI and OneCore voices through the same
  API.
- Add explicit x86, x64, and ARM64 build and package targets.
- Add Windows CI coverage and installed-package consumer verification.
- Standardize build, install, and package output directories.
- Keep PCM synthesis independent from the system's playback device.
- Test PCM synthesis for every installed voice and add a separate manual
  playback test for listening to each voice.
- Add relocatable CMake package exports and an installed-package consumer test.
- Validate the returned WAV/PCM format and make COM-allocated strings and
  Windows error messages exception-safe.
- Add validation for embedded NUL text and cross-thread API access.
- Initialize WinRT speech synthesis in a multithreaded apartment to avoid
  blocking OneCore synthesis on the default single-threaded apartment.
- Record build profile, time zone, duration, exit status, and package validation
  in build logs.
- Publish the complete PolyForm Noncommercial License 1.0.0 text.
