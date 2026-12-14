#include "windows_speech_synthesis/speech_synthesizer.hpp"

#include <iostream>
#include <string>

int wmain() {
    try {
        windows_speech_synthesis::SpeechSynthesizer speech;
        const auto voices = speech.voices();
        std::wcout << L"Installed Windows speech voices: " << voices.size() << L'\n';
        for (const auto& voice : voices) {
            std::wcout << L" - " << voice.name;
            if (!voice.language.empty()) std::wcout << L" (" << voice.language << L')';
            std::wcout << L'\n';
        }

        speech.speak(L"Windows speech synthesis is ready.");
        std::wcout << L"Press Enter to stop speech and exit.\n";
        std::wstring line;
        std::getline(std::wcin, line);
        speech.stop();
    } catch (const windows_speech_synthesis::SpeechError& error) {
        std::cerr << "Windows speech synthesis failed: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
