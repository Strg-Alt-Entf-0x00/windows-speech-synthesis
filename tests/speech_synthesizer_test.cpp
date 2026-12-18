#include "windows_speech_synthesis/speech_synthesizer.hpp"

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

} // namespace

int main() {
    try {
        windows_speech_synthesis::SpeechSynthesizer speech;
        const auto installedVoices = speech.voices();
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
            std::cout << "[SKIP] PCM synthesis requires an installed SAPI voice\n";
        } else {
            const auto audio = speech.synthesize_pcm16(L"Speech synthesis test.");
            require(audio.sampleRateHz == 22050, "Synthesized PCM sample rate mismatch");
            require(!audio.monoSamples.empty(), "Speech synthesis returned no PCM samples");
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
