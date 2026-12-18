#include "windows_speech_synthesis/speech_synthesizer.hpp"

#include <windows.h>
#include <sapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <utility>

namespace windows_speech_synthesis {

namespace {

using Microsoft::WRL::ComPtr;

std::string to_utf8(const std::wstring& value) {
    if (value.empty() ||
        value.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        return {};
    }
    const int size = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
        nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(static_cast<size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
            static_cast<int>(value.size()), result.data(), size, nullptr, nullptr) != size) {
        return {};
    }
    return result;
}

std::string make_error_message(HRESULT result, const std::string& context) {
    LPWSTR message = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, static_cast<DWORD>(result), 0,
        reinterpret_cast<LPWSTR>(&message), 0, nullptr);
    std::unique_ptr<wchar_t, decltype(&LocalFree)> messageOwner(message, &LocalFree);
    std::string formatted = length != 0 && message
        ? to_utf8(std::wstring(message, length))
        : std::string{};

    std::string output = context;
    if (!formatted.empty()) {
        while (!formatted.empty() &&
            (formatted.back() == '\r' || formatted.back() == '\n' || formatted.back() == ' ')) {
            formatted.pop_back();
        }
        output += ": " + formatted;
    }
    return output;
}

void check_hresult(HRESULT result, const char* context) {
    if (FAILED(result)) throw SpeechError(result, context);
}

std::wstring token_string_value(ISpDataKey* attributes, const wchar_t* key) {
    LPWSTR value = nullptr;
    const HRESULT result = attributes->GetStringValue(key, &value);
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> valueOwner(value, &CoTaskMemFree);
    if (FAILED(result) || !value) return {};
    return std::wstring(value);
}

ComPtr<ISpObjectTokenCategory> create_voice_category() {
    ComPtr<ISpObjectTokenCategory> category;
    check_hresult(CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_ALL,
        IID_PPV_ARGS(category.GetAddressOf())),
        "Could not open the Windows speech voice category");
    check_hresult(category->SetId(SPCAT_VOICES, FALSE),
        "Could not select the Windows speech voice category");
    return category;
}

std::wstring locale_from_language(const std::wstring& language) {
    const size_t separator = language.find_first_of(L";, ");
    const std::wstring firstLanguage = language.substr(0, separator);
    if (firstLanguage.empty()) return {};

    wchar_t* end = nullptr;
    const unsigned long languageId = std::wcstoul(firstLanguage.c_str(), &end, 16);
    if (end == firstLanguage.c_str() || *end != L'\0' || languageId > 0xFFFFUL) return {};

    wchar_t localeName[LOCALE_NAME_MAX_LENGTH]{};
    const LCID localeId = MAKELCID(static_cast<LANGID>(languageId), SORT_DEFAULT);
    if (LCIDToLocaleName(localeId, localeName, LOCALE_NAME_MAX_LENGTH, 0) == 0) return {};
    return localeName;
}

} // namespace

SpeechError::SpeechError(HRESULT result, const std::string& context)
    : std::runtime_error(make_error_message(result, context)), result_(result) {}

struct SpeechSynthesizer::Impl {
    ComPtr<ISpVoice> voice;
    std::thread::id ownerThread = std::this_thread::get_id();
    bool uninitializeCom = false;
    std::wstring voiceId;
    int rate = 0;
    unsigned int volume = 100;

    Impl() {
        const HRESULT comResult = CoInitializeEx(
            nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE) {
            throw SpeechError(comResult, "Could not initialize COM for speech synthesis");
        }
        uninitializeCom = SUCCEEDED(comResult);

        const HRESULT createResult = CoCreateInstance(
            CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_PPV_ARGS(voice.GetAddressOf()));
        if (FAILED(createResult)) {
            if (uninitializeCom) {
                CoUninitialize();
                uninitializeCom = false;
            }
            throw SpeechError(createResult, "Could not create the Windows speech synthesizer");
        }
    }

    ~Impl() {
        voice.Reset();
        if (uninitializeCom) CoUninitialize();
    }

    void verify_thread() const {
        if (std::this_thread::get_id() != ownerThread) {
            throw SpeechError(RPC_E_WRONG_THREAD,
                "SpeechSynthesizer must be used on its creating thread");
        }
    }
};

SpeechSynthesizer::SpeechSynthesizer() : impl_(std::make_unique<Impl>()) {}

SpeechSynthesizer::~SpeechSynthesizer() = default;

std::vector<VoiceInfo> SpeechSynthesizer::voices() const {
    impl_->verify_thread();
    const auto category = create_voice_category();
    ComPtr<IEnumSpObjectTokens> tokens;
    check_hresult(category->EnumTokens(nullptr, nullptr, tokens.GetAddressOf()),
        "Could not enumerate installed Windows speech voices");

    std::vector<VoiceInfo> result;
    for (;;) {
        ComPtr<ISpObjectToken> token;
        ULONG fetched = 0;
        const HRESULT nextResult = tokens->Next(1, token.GetAddressOf(), &fetched);
        if (nextResult == S_FALSE || fetched == 0) break;
        check_hresult(nextResult, "Could not read an installed Windows speech voice");

        VoiceInfo info;
        LPWSTR id = nullptr;
        const HRESULT idResult = token->GetId(&id);
        std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> idOwner(id, &CoTaskMemFree);
        check_hresult(idResult, "Could not read a Windows speech voice identifier");
        info.id = id ? id : L"";

        LPWSTR description = nullptr;
        const HRESULT descriptionResult = token->GetStringValue(nullptr, &description);
        std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> descriptionOwner(
            description, &CoTaskMemFree);
        if (SUCCEEDED(descriptionResult) && description) {
            info.name = description;
        } else {
            ComPtr<ISpDataKey> attributes;
            if (SUCCEEDED(token->OpenKey(L"Attributes", attributes.GetAddressOf()))) {
                info.name = token_string_value(attributes.Get(), L"Name");
            }
            if (info.name.empty()) info.name = info.id;
        }

        ComPtr<ISpDataKey> attributes;
        if (SUCCEEDED(token->OpenKey(L"Attributes", attributes.GetAddressOf()))) {
            const std::wstring language = token_string_value(attributes.Get(), L"Language");
            info.language = locale_from_language(language);
        }
        result.push_back(std::move(info));
    }
    return result;
}

void SpeechSynthesizer::set_voice(std::wstring_view voiceId) {
    impl_->verify_thread();
    if (voiceId.empty()) {
        check_hresult(impl_->voice->SetVoice(nullptr), "Could not select the default Windows voice");
        impl_->voiceId.clear();
        return;
    }

    const std::wstring id(voiceId);
    ComPtr<ISpObjectToken> token;
    check_hresult(CoCreateInstance(CLSID_SpObjectToken, nullptr, CLSCTX_ALL,
        IID_PPV_ARGS(token.GetAddressOf())),
        "Could not create a Windows speech voice token");
    check_hresult(token->SetId(nullptr, id.c_str(), FALSE),
        "The selected Windows speech voice is not installed");
    check_hresult(impl_->voice->SetVoice(token.Get()),
        "Could not select the Windows speech voice");
    impl_->voiceId = id;
}

void SpeechSynthesizer::set_rate(int rate) {
    impl_->verify_thread();
    if (rate < -10 || rate > 10) {
        throw SpeechError(E_INVALIDARG, "Speech rate must be between -10 and 10");
    }
    check_hresult(impl_->voice->SetRate(rate), "Could not set the Windows speech rate");
    impl_->rate = rate;
}

void SpeechSynthesizer::set_volume(unsigned int volume) {
    impl_->verify_thread();
    if (volume > 100) {
        throw SpeechError(E_INVALIDARG, "Speech volume must be between 0 and 100");
    }
    check_hresult(impl_->voice->SetVolume(static_cast<USHORT>(volume)),
        "Could not set the Windows speech volume");
    impl_->volume = volume;
}

PcmAudio SpeechSynthesizer::synthesize_pcm16(std::wstring_view text) {
    impl_->verify_thread();
    if (text.empty() || text.find(L'\0') != std::wstring_view::npos) {
        throw SpeechError(E_INVALIDARG, "Speech text must be non-empty and contain no NUL characters");
    }

    constexpr std::uint32_t sampleRateHz = 22050;
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = sampleRateHz;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    ComPtr<IStream> memoryStream;
    check_hresult(CreateStreamOnHGlobal(nullptr, TRUE, memoryStream.GetAddressOf()),
        "Could not create an in-memory speech stream");
    ComPtr<ISpStream> speechStream;
    check_hresult(CoCreateInstance(CLSID_SpStream, nullptr, CLSCTX_ALL,
        IID_PPV_ARGS(speechStream.GetAddressOf())),
        "Could not create a Windows speech stream");
    check_hresult(speechStream->SetBaseStream(
        memoryStream.Get(), SPDFID_WaveFormatEx, &format),
        "Could not configure the Windows speech stream");
    ComPtr<ISpVoice> synthesisVoice;
    check_hresult(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL,
        IID_PPV_ARGS(synthesisVoice.GetAddressOf())),
        "Could not create a Windows speech synthesizer for PCM output");
    if (!impl_->voiceId.empty()) {
        ComPtr<ISpObjectToken> token;
        check_hresult(CoCreateInstance(CLSID_SpObjectToken, nullptr, CLSCTX_ALL,
            IID_PPV_ARGS(token.GetAddressOf())),
            "Could not create a Windows speech voice token for PCM output");
        check_hresult(token->SetId(nullptr, impl_->voiceId.c_str(), FALSE),
            "The selected Windows speech voice is not installed");
        check_hresult(synthesisVoice->SetVoice(token.Get()),
            "Could not select the Windows speech voice for PCM output");
    }
    check_hresult(synthesisVoice->SetRate(impl_->rate),
        "Could not set the Windows speech rate for PCM output");
    check_hresult(synthesisVoice->SetVolume(static_cast<USHORT>(impl_->volume)),
        "Could not set the Windows speech volume for PCM output");
    const std::wstring terminatedText(text);
    check_hresult(synthesisVoice->SetOutput(speechStream.Get(), TRUE),
        "Could not route speech synthesis to an in-memory stream");

    check_hresult(synthesisVoice->Speak(terminatedText.c_str(), SPF_DEFAULT, nullptr),
        "Windows speech synthesis failed");

    STATSTG stats{};
    check_hresult(memoryStream->Stat(&stats, STATFLAG_NONAME),
        "Could not inspect synthesized speech data");
    constexpr ULONGLONG maximumAudioBytes = 64ULL * 1024ULL * 1024ULL;
    if (stats.cbSize.QuadPart == 0 || stats.cbSize.QuadPart > maximumAudioBytes ||
        stats.cbSize.QuadPart % sizeof(std::int16_t) != 0) {
        throw SpeechError(E_FAIL, "Windows returned invalid or oversized PCM speech data");
    }

    LARGE_INTEGER start{};
    check_hresult(memoryStream->Seek(start, STREAM_SEEK_SET, nullptr),
        "Could not rewind synthesized speech data");
    const size_t byteCount = static_cast<size_t>(stats.cbSize.QuadPart);
    std::vector<std::byte> bytes(byteCount);
    size_t readTotal = 0;
    while (readTotal < byteCount) {
        const ULONG request = static_cast<ULONG>(std::min<size_t>(
            byteCount - readTotal, static_cast<size_t>(std::numeric_limits<ULONG>::max())));
        ULONG read = 0;
        check_hresult(memoryStream->Read(bytes.data() + readTotal, request, &read),
            "Could not read synthesized speech data");
        if (read == 0) {
            throw SpeechError(E_FAIL, "Windows returned incomplete PCM speech data");
        }
        readTotal += read;
    }

    auto read_u32 = [&](size_t offset) -> std::uint32_t {
        return static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset])) |
            (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 1])) << 8) |
            (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 2])) << 16) |
            (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 3])) << 24);
    };
    auto read_u16 = [&](size_t offset) -> std::uint16_t {
        return static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[offset])) |
            static_cast<std::uint16_t>(
                static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[offset + 1])) << 8);
    };
    auto has_id = [&](size_t offset, const char* id) {
        return offset + 4 <= bytes.size() &&
            std::to_integer<char>(bytes[offset]) == id[0] &&
            std::to_integer<char>(bytes[offset + 1]) == id[1] &&
            std::to_integer<char>(bytes[offset + 2]) == id[2] &&
            std::to_integer<char>(bytes[offset + 3]) == id[3];
    };
    size_t pcmOffset = 0;
    size_t pcmByteCount = byteCount;
    const bool riffHeader = byteCount >= 12 && has_id(0, "RIFF") && has_id(8, "WAVE");
    if (riffHeader) {
        const uint64_t riffEnd64 = static_cast<uint64_t>(read_u32(4)) + 8;
        if (riffEnd64 > byteCount || riffEnd64 < 12) {
            throw SpeechError(E_FAIL, "Windows returned an invalid WAV speech length");
        }
        const size_t riffEnd = static_cast<size_t>(riffEnd64);
        pcmByteCount = 0;
        bool formatFound = false;
        size_t offset = 12;
        for (; offset + 8 <= riffEnd;) {
            const uint32_t chunkSize = read_u32(offset + 4);
            const size_t chunkOffset = offset + 8;
            if (chunkSize > riffEnd - chunkOffset) {
                throw SpeechError(E_FAIL, "Windows returned a truncated WAV speech chunk");
            }
            if (has_id(offset, "fmt ")) {
                if (chunkSize < 16) {
                    throw SpeechError(E_FAIL, "Windows returned an incomplete WAV speech format");
                }
                const uint16_t formatTag = read_u16(chunkOffset);
                const uint16_t channels = read_u16(chunkOffset + 2);
                const uint32_t sampleRate = read_u32(chunkOffset + 4);
                const uint32_t averageBytesPerSecond = read_u32(chunkOffset + 8);
                const uint16_t blockAlign = read_u16(chunkOffset + 12);
                const uint16_t bitsPerSample = read_u16(chunkOffset + 14);
                formatFound = formatTag == WAVE_FORMAT_PCM && channels == 1 &&
                    sampleRate == sampleRateHz && averageBytesPerSecond == sampleRateHz * 2 &&
                    blockAlign == 2 && bitsPerSample == 16;
            } else if (has_id(offset, "data")) {
                pcmOffset = chunkOffset;
                pcmByteCount = chunkSize;
            }
            const size_t paddedChunkSize = static_cast<size_t>(chunkSize) + (chunkSize & 1U);
            if (paddedChunkSize > riffEnd - chunkOffset) {
                throw SpeechError(E_FAIL, "Windows returned a WAV chunk without required padding");
            }
            offset = chunkOffset + paddedChunkSize;
        }
        if (offset != riffEnd) {
            throw SpeechError(E_FAIL, "Windows returned a truncated WAV speech chunk header");
        }
        if (!formatFound || pcmByteCount == 0) {
            throw SpeechError(E_FAIL, "Windows returned unsupported WAV speech audio");
        }
    } else if (byteCount >= 4 && (has_id(0, "RIFF") || has_id(0, "RIFX"))) {
        throw SpeechError(E_FAIL, "Windows returned an invalid WAV speech header");
    }
    if (pcmByteCount == 0 || pcmByteCount % sizeof(std::int16_t) != 0) {
        throw SpeechError(E_FAIL, "Windows returned invalid PCM speech data");
    }

    PcmAudio output;
    output.sampleRateHz = sampleRateHz;
    output.monoSamples.resize(pcmByteCount / sizeof(std::int16_t));
    std::memcpy(output.monoSamples.data(), bytes.data() + pcmOffset, pcmByteCount);
    return output;
}

void SpeechSynthesizer::speak(std::wstring_view text) {
    impl_->verify_thread();
    if (text.empty() || text.find(L'\0') != std::wstring_view::npos) {
        throw SpeechError(E_INVALIDARG, "Speech text must be non-empty and contain no NUL characters");
    }
    const std::wstring terminatedText(text);
    check_hresult(impl_->voice->Speak(
        terminatedText.c_str(), SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr),
        "Windows could not start speech synthesis");
}

void SpeechSynthesizer::stop() {
    impl_->verify_thread();
    check_hresult(impl_->voice->Speak(
        nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr),
        "Could not stop Windows speech synthesis");
}

void SpeechSynthesizer::pause() {
    impl_->verify_thread();
    check_hresult(impl_->voice->Pause(), "Could not pause Windows speech synthesis");
}

void SpeechSynthesizer::resume() {
    impl_->verify_thread();
    check_hresult(impl_->voice->Resume(), "Could not resume Windows speech synthesis");
}

bool SpeechSynthesizer::is_speaking() const {
    impl_->verify_thread();
    SPVOICESTATUS status{};
    check_hresult(impl_->voice->GetStatus(&status, nullptr),
        "Could not read Windows speech status");
    return status.dwRunningState == SPRS_IS_SPEAKING;
}

} // namespace windows_speech_synthesis
