#include "windows_speech_synthesis/speech_synthesizer.hpp"

#include <windows.h>

#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        std::exit(1);
    }
}

std::string to_utf8(const std::wstring& value) {
    if (value.empty()) {
        return {};
    }

    const int size = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return "[unavailable]";
    }

    std::string result(static_cast<std::size_t>(size), '\0');
    const int converted = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), result.data(), size, nullptr, nullptr);
    return converted == size ? result : "[unavailable]";
}

} // namespace

int main() {
    try {
        std::cerr << "[INFO] Creating speech synthesizer\n";
        windows_speech_synthesis::SpeechSynthesizer speech;
        std::cerr << "[INFO] Enumerating installed voices\n";
        const auto installedVoices = speech.voices();
        std::cerr << "[INFO] Found " << installedVoices.size() << " installed voices\n";
        for (const auto& voice : installedVoices) {
            require(!voice.id.empty(), "Enumerated voice has an empty token identifier");
            require(!voice.name.empty(), "Enumerated voice has an empty display name");
        }
        if (!installedVoices.empty()) {
            speech.set_voice(installedVoices.front().id);
            speech.set_voice(L"");
        }
        speech.set_rate(-3);
        speech.set_volume(70);
        if (installedVoices.empty()) {
            std::cout << "[SKIP] PCM synthesis requires an installed speech voice\n";
        } else {
            bool testedOneCoreSsmlEscaping = false;
            for (const auto& voice : installedVoices) {
                speech.set_voice(voice.id);
                std::cerr << "[INFO] Synthesizing with "
                          << (voice.engine == windows_speech_synthesis::VoiceEngine::Sapi
                                ? "SAPI" : "OneCore")
                          << " voice " << to_utf8(voice.name) << '\n';
                const auto audio = speech.synthesize_pcm16(L"Speech synthesis test.");
                require(audio.sampleRateHz != 0,
                    "Synthesized PCM sample rate is zero");
                if (voice.engine == windows_speech_synthesis::VoiceEngine::Sapi) {
                    require(audio.sampleRateHz == 22050,
                        "SAPI PCM sample rate mismatch");
                }
                require(!audio.monoSamples.empty(),
                    "Speech synthesis returned no PCM samples");
                std::cout << "[PASS] "
                          << (voice.engine == windows_speech_synthesis::VoiceEngine::Sapi
                                ? "SAPI" : "OneCore")
                          << " voice " << to_utf8(voice.name);
                if (!voice.language.empty()) {
                    std::cout << " (" << to_utf8(voice.language) << ')';
                }
                std::cout << " generated " << audio.monoSamples.size()
                          << " PCM samples at " << audio.sampleRateHz << " Hz\n";
                if (voice.engine == windows_speech_synthesis::VoiceEngine::OneCore &&
                    !testedOneCoreSsmlEscaping) {
                    speech.set_rate(-10);
                    speech.set_volume(0);
                    const auto escapedTextAudio = speech.synthesize_pcm16(
                        L"OneCore XML & <characters> \"must\" be escaped.");
                    require(!escapedTextAudio.monoSamples.empty(),
                        "OneCore synthesis failed at minimum rate and volume");
                    speech.set_rate(10);
                    speech.set_volume(100);
                    const auto maximumSettingsAudio = speech.synthesize_pcm16(
                        L"OneCore speech at maximum settings.");
                    require(!maximumSettingsAudio.monoSamples.empty(),
                        "OneCore synthesis failed at maximum rate and volume");
                    speech.set_rate(-3);
                    speech.set_volume(70);
                    testedOneCoreSsmlEscaping = true;
                }
            }
            speech.set_voice(L"");
            const auto repeatedAudio = speech.synthesize_pcm16(L"Repeated PCM synthesis test.");
            require(repeatedAudio.sampleRateHz == 22050,
                "Repeated PCM synthesis sample rate mismatch");
            require(!repeatedAudio.monoSamples.empty(),
                "Repeated PCM synthesis returned no samples");
            std::cout << "[PASS] PCM synthesis passed with " << installedVoices.size()
                      << " installed voice(s)\n";
        }

        speech.set_rate(-10);
        speech.set_rate(0);
        speech.set_rate(10);
        speech.set_volume(0);
        speech.set_volume(100);

        bool rejectedRate = false;
        try {
            speech.set_rate(11);
        } catch (const windows_speech_synthesis::SpeechError& error) {
            rejectedRate = error.result() == E_INVALIDARG;
        }
        require(rejectedRate, "Out-of-range speech rate was not rejected");

        bool rejectedVolume = false;
        try {
            speech.set_volume(101);
        } catch (const windows_speech_synthesis::SpeechError& error) {
            rejectedVolume = error.result() == E_INVALIDARG;
        }
        require(rejectedVolume, "Out-of-range speech volume was not rejected");

        bool rejectedEmptyText = false;
        try {
            speech.speak(L"");
        } catch (const windows_speech_synthesis::SpeechError& error) {
            rejectedEmptyText = error.result() == E_INVALIDARG;
        }
        require(rejectedEmptyText, "Empty speech text was not rejected");

        bool rejectedEmptyPcmText = false;
        try {
            static_cast<void>(speech.synthesize_pcm16(L""));
        } catch (const windows_speech_synthesis::SpeechError& error) {
            rejectedEmptyPcmText = error.result() == E_INVALIDARG;
        }
        require(rejectedEmptyPcmText, "Empty PCM synthesis text was not rejected");

        const std::wstring textWithNul{L'a', L'\0', L'b'};
        bool rejectedNulText = false;
        try {
            static_cast<void>(speech.synthesize_pcm16(textWithNul));
        } catch (const windows_speech_synthesis::SpeechError& error) {
            rejectedNulText = error.result() == E_INVALIDARG;
        }
        require(rejectedNulText, "Speech text containing NUL was not rejected");

        bool rejectedControlText = false;
        try {
            static_cast<void>(speech.synthesize_pcm16(L"Control \x0001 character"));
        } catch (const windows_speech_synthesis::SpeechError& error) {
            rejectedControlText = error.result() == E_INVALIDARG;
        }
        require(rejectedControlText, "Speech text containing XML control characters was not rejected");

        bool rejectedIncompleteSurrogate = false;
        const std::wstring incompleteSurrogate{L'a', L'\xD800'};
        try {
            static_cast<void>(speech.speak(incompleteSurrogate));
        } catch (const windows_speech_synthesis::SpeechError& error) {
            rejectedIncompleteSurrogate = error.result() == E_INVALIDARG;
        }
        require(rejectedIncompleteSurrogate,
            "Speech text containing an incomplete UTF-16 surrogate was not rejected");

        bool rejectedWrongThread = false;
        std::thread otherThread([&speech, &rejectedWrongThread] {
            try {
                static_cast<void>(speech.is_speaking());
            } catch (const windows_speech_synthesis::SpeechError& error) {
                rejectedWrongThread = error.result() == RPC_E_WRONG_THREAD;
            }
        });
        otherThread.join();
        require(rejectedWrongThread, "Cross-thread access was not rejected");
    } catch (const windows_speech_synthesis::SpeechError& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }

    std::cout << "[PASS] Windows speech synthesis API smoke tests passed\n";
    return 0;
}
