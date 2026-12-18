#include "windows_speech_synthesis/speech_synthesizer.hpp"

#include <chrono>
#include <iostream>
#include <thread>

int wmain() {
    try {
        windows_speech_synthesis::SpeechSynthesizer speech;
        const auto voices = speech.voices();
        if (voices.empty()) {
            std::wcerr << L"[FAIL] No installed Windows speech voices were found.\n";
            return 1;
        }

        for (const auto& voice : voices) {
            speech.set_voice(voice.id);
            std::wcout << L"[INFO] Speaking with "
                       << (voice.engine == windows_speech_synthesis::VoiceEngine::Sapi
                            ? L"SAPI" : L"OneCore")
                       << L" voice: " << voice.name;
            if (!voice.language.empty()) {
                std::wcout << L" (" << voice.language << L')';
            }
            std::wcout << L'\n';

            speech.speak(L"This is a test of this installed Windows speech voice.");
            const auto deadline = std::chrono::steady_clock::now() +
                std::chrono::seconds(30);
            bool started = false;
            do {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                started = speech.is_speaking();
            } while (!started && std::chrono::steady_clock::now() < deadline);
            if (!started) {
                std::wcerr << L"[FAIL] Playback did not start for voice: "
                           << voice.name << L'\n';
                return 1;
            }

            if (voice.engine == windows_speech_synthesis::VoiceEngine::OneCore) {
                speech.pause();
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (speech.is_speaking()) {
                    std::wcerr << L"[FAIL] Playback did not pause for voice: "
                               << voice.name << L'\n';
                    return 1;
                }

                speech.resume();
                bool resumed = false;
                do {
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                    resumed = speech.is_speaking();
                } while (!resumed && std::chrono::steady_clock::now() < deadline);
                if (!resumed) {
                    std::wcerr << L"[FAIL] Playback did not resume for voice: "
                               << voice.name << L'\n';
                    return 1;
                }
            }

            while (speech.is_speaking() &&
                   std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            if (speech.is_speaking()) {
                std::wcerr << L"[FAIL] Playback timed out for voice: "
                           << voice.name << L'\n';
                return 1;
            }
            std::wcout << L"[PASS] Playback completed for: " << voice.name << L'\n';
        }

        speech.set_voice(L"");
        std::wcout << L"[PASS] All installed voices completed playback.\n";
    } catch (const windows_speech_synthesis::SpeechError& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }

    return 0;
}
