#pragma once

#include <winerror.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace windows_speech_synthesis {

enum class VoiceEngine {
    Sapi,
    OneCore
};

struct VoiceInfo {
    std::wstring id;
    std::wstring name;
    std::wstring language;
    VoiceEngine engine = VoiceEngine::Sapi;

    bool operator==(const VoiceInfo&) const = default;
};

struct PcmAudio {
    std::uint32_t sampleRateHz = 22050;
    std::vector<std::int16_t> monoSamples;
};

class SpeechError final : public std::runtime_error {
public:
    SpeechError(HRESULT result, const std::string& context);

    [[nodiscard]] HRESULT result() const noexcept { return result_; }

private:
    HRESULT result_;
};

class SpeechSynthesizer final {
public:
    SpeechSynthesizer();
    ~SpeechSynthesizer();

    SpeechSynthesizer(const SpeechSynthesizer&) = delete;
    SpeechSynthesizer& operator=(const SpeechSynthesizer&) = delete;
    SpeechSynthesizer(SpeechSynthesizer&&) = delete;
    SpeechSynthesizer& operator=(SpeechSynthesizer&&) = delete;

    [[nodiscard]] std::vector<VoiceInfo> voices() const;
    void set_voice(std::wstring_view voiceId);
    void set_rate(int rate);
    void set_volume(unsigned int volume);
    [[nodiscard]] PcmAudio synthesize_pcm16(std::wstring_view text);
    void speak(std::wstring_view text);
    void stop();
    void pause();
    void resume();
    [[nodiscard]] bool is_speaking() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace windows_speech_synthesis
