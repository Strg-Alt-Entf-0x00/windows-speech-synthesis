#include "windows_speech_synthesis/speech_synthesizer.hpp"

#include <windows.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {

std::string utf8(const std::wstring& value) {
    if (value.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
        nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string result(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
            static_cast<int>(value.size()), result.data(), size, nullptr, nullptr) != size) {
        return {};
    }
    return result;
}

void write_u16(std::ofstream& output, std::uint16_t value) {
    const char bytes[] = {
        static_cast<char>(value & 0xff),
        static_cast<char>((value >> 8) & 0xff)};
    output.write(bytes, sizeof(bytes));
}

void write_u32(std::ofstream& output, std::uint32_t value) {
    const char bytes[] = {
        static_cast<char>(value & 0xff),
        static_cast<char>((value >> 8) & 0xff),
        static_cast<char>((value >> 16) & 0xff),
        static_cast<char>((value >> 24) & 0xff)};
    output.write(bytes, sizeof(bytes));
}

void write_wave(
    const std::filesystem::path& path,
    const windows_speech_synthesis::PcmAudio& audio) {
    if (audio.monoSamples.empty() ||
        audio.sampleRateHz == 0 ||
        audio.sampleRateHz > (UINT32_MAX / 2U)) {
        throw std::runtime_error("Invalid PCM data");
    }
    const std::uint64_t dataBytes64 =
        static_cast<std::uint64_t>(audio.monoSamples.size()) * sizeof(std::int16_t);
    if (dataBytes64 == 0 || dataBytes64 > UINT32_MAX - 36U) {
        throw std::runtime_error("PCM data is too large for a RIFF/WAVE file");
    }
    const auto dataBytes = static_cast<std::uint32_t>(dataBytes64);

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw std::runtime_error("Could not create output file");
    }
    output.write("RIFF", 4);
    write_u32(output, 36U + dataBytes);
    output.write("WAVEfmt ", 8);
    write_u32(output, 16);
    write_u16(output, 1);
    write_u16(output, 1);
    write_u32(output, audio.sampleRateHz);
    write_u32(output, audio.sampleRateHz * 2U);
    write_u16(output, 2);
    write_u16(output, 16);
    output.write("data", 4);
    write_u32(output, dataBytes);
    for (const std::int16_t sample : audio.monoSamples) {
        write_u16(output, static_cast<std::uint16_t>(sample));
    }
    if (!output) {
        throw std::runtime_error("Could not finish output file");
    }
}

std::string csv_escape(const std::string& value) {
    if (value.find_first_of(",\"\r\n") == std::string::npos) {
        return value;
    }
    std::string escaped = "\"";
    for (const char character : value) {
        escaped += character;
        if (character == '"') {
            escaped += '"';
        }
    }
    escaped += '"';
    return escaped;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc > 5) {
            std::wcerr << L"Usage: synthesize_waves [output-directory [text [rate [volume]]]]\n";
            return 2;
        }
        const std::filesystem::path outputDirectory =
            argc >= 2 ? std::filesystem::path(argv[1]) :
            std::filesystem::current_path() / L".data" / L"speech-probes" / L"latest";
        const std::wstring text =
            argc >= 3 ? argv[2] :
            L"Windows speech synthesis voice probe. This is a sample for listening and quality review.";
        int rate = 0;
        if (argc >= 4) {
            rate = std::stoi(argv[3]);
        }
        unsigned int volume = 100;
        if (argc >= 5) {
            volume = static_cast<unsigned int>(std::stoul(argv[4]));
        }
        std::filesystem::create_directories(outputDirectory);

        windows_speech_synthesis::SpeechSynthesizer speech;
        const auto voices = speech.voices();
        speech.set_rate(rate);
        speech.set_volume(volume);
        std::ofstream manifest(outputDirectory / "voices.csv",
            std::ios::binary | std::ios::trunc);
        if (!manifest) {
            throw std::runtime_error("Could not create manifest");
        }
        manifest << "file,engine,name,language,rate,volume,sample_rate_hz,samples\n";

        for (std::size_t index = 0; index < voices.size(); ++index) {
            const auto& voice = voices[index];
            speech.set_voice(voice.id);
            const auto audio = speech.synthesize_pcm16(text);

            std::ostringstream fileName;
            fileName << std::setfill('0') << std::setw(3) << index << '-'
                     << (voice.engine == windows_speech_synthesis::VoiceEngine::Sapi
                            ? "SAPI" : "OneCore")
                     << ".wav";
            const std::filesystem::path filePath =
                outputDirectory / std::filesystem::path(fileName.str());
            write_wave(filePath, audio);

            const std::string engine =
                voice.engine == windows_speech_synthesis::VoiceEngine::Sapi
                    ? "SAPI" : "OneCore";
            manifest << csv_escape(fileName.str()) << ','
                     << csv_escape(engine) << ','
                     << csv_escape(utf8(voice.name)) << ','
                     << csv_escape(utf8(voice.language)) << ','
                     << rate << ',' << volume << ',' << audio.sampleRateHz << ','
                     << audio.monoSamples.size() << '\n';
            std::wcout << L"[PASS] " << filePath.wstring() << L'\n';
        }

        std::wcout << L"Generated " << voices.size()
                   << L" WAV probe(s) in " << outputDirectory.wstring() << L"\n";
    } catch (const windows_speech_synthesis::SpeechError& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
    return 0;
}
