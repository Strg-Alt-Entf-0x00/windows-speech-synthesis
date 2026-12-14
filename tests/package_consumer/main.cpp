#include <windows_speech_synthesis/speech_synthesizer.hpp>

int main() {
    windows_speech_synthesis::SpeechSynthesizer speech;
    static_cast<void>(speech.voices());
}
