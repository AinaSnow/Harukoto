#pragma once
#include "MixedComposition.h"
#include <charconv>
#include <filesystem>
#include <fstream>
#include <cstdint>
#include <string_view>

inline bool validPackageUnicode(const std::string &text, bool kana = false, bool empty = false) {
    size_t count = 0;
    for (size_t i = 0; i < text.size();) {
        uint32_t cp = static_cast<unsigned char>(text[i++]);
        unsigned n = 0; uint32_t minimum = 0;
        if (cp >= 0xc2 && cp <= 0xdf) { cp &= 31; n = 1; minimum = 0x80; }
        else if (cp >= 0xe0 && cp <= 0xef) { cp &= 15; n = 2; minimum = 0x800; }
        else if (cp >= 0xf0 && cp <= 0xf4) { cp &= 7; n = 3; minimum = 0x10000; }
        else if (cp >= 0x80) return false;
        if (i + n > text.size()) return false;
        while (n--) {
            const auto next = static_cast<unsigned char>(text[i++]);
            if ((next & 0xc0) != 0x80) return false;
            cp = (cp << 6) | (next & 63);
        }
        if (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff) || cp < 32 || cp == 127) return false;
        if (kana && !((cp >= 0x3041 && cp <= 0x3096) || cp == 0x30fc)) return false;
        if (++count > 128) return false;
    }
    return count != 0 || empty;
}

// CURRENT is replaced only after both files in its immutable snapshot are complete.
// A failed optional package load must never prevent the base IME from starting.
struct JapanesePackageSnapshot {
    std::string generation;
    std::vector<JapaneseWord> words;
};

namespace japanese_package_detail {
inline std::string_view take(std::string_view &input, char delimiter) {
    const auto end = input.find(delimiter);
    const auto part = input.substr(0, end);
    input.remove_prefix(part.size() + (end != input.npos ? 1 : 0));
    return part;
}

inline bool parseWeight(std::string_view field, int &weight) {
    const auto end = field.data() + field.size();
    const auto parsed = std::from_chars(field.data(), end, weight);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        // Preserve readJapaneseWords' std::stoi grammar (e.g. leading spaces or '+').
        // An invalid or overflowing field rejects the entire snapshot in the caller.
        size_t used = 0;
        weight = std::stoi(std::string(field), &used);
        if (used != field.size()) return false;
    }
    return weight > 0 && weight <= 10000;
}
}

inline std::optional<JapanesePackageSnapshot> readJapanesePackageSnapshot(const std::filesystem::path &root) noexcept {
    try {
        std::ifstream pointer(root / "CURRENT", std::ios::binary);
        char generation[33]{};
        pointer.read(generation, sizeof(generation));
        if (pointer.gcount() != 32 || !std::all_of(generation, generation + 32, [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        })) return {};
        const auto path = root / std::string(generation, 32) / "enabled.tsv";
        std::error_code error;
        const auto size = std::filesystem::file_size(path, error);
        if (error || size > 256 * 1024 * 1024) return {};
        std::ifstream file(path, std::ios::binary);
        if (!file) return {};
        std::string bytes(static_cast<size_t>(size), '\0');
        if (!file.read(bytes.data(), static_cast<std::streamsize>(bytes.size())) || file.peek() != EOF) return {};
#ifdef HARUKOTO_PERF03
        perf03::mark(perf03::themeFile);
#endif
        using japanese_package_detail::take;
        std::string_view input(bytes);
        size_t count = 0;
        while (!input.empty()) {
            const auto line = take(input, '\n');
            if (++count > 500000 || line.empty() || line.size() > 4096 || line.front() == '#' ||
                std::count(line.begin(), line.end(), '|') != 5 ||
                line.find('\t') != line.npos || line.find('\r') != line.npos) return {};
            const auto end = line.find('|');
            if (end < 2 || end > 256 || !std::all_of(line.begin(), line.begin() + end, [](char c) { return c >= 'a' && c <= 'z'; })) return {};
        }
#ifdef HARUKOTO_PERF03
        perf03::mark(perf03::themeRows);
#endif
        // Unlike the base dictionary, enabled.tsv has exactly six fields and one
        // lowercase reading per row. Copy each field only into its owning word.
        std::vector<JapaneseWord> words;
        words.reserve(count);
        bool sorted = true;
        input = bytes;
        while (!input.empty()) {
            auto line = take(input, '\n');
            const auto reading = take(line, '|');
            const auto text = take(line, '|');
            const auto weightField = take(line, '|');
            const auto kana = take(line, '|');
            const auto source = take(line, '|');
            const auto chinese = line; // An empty final field is valid.
            int weight = 0;
            if (text.empty() || text.size() > 512 || kana.size() > 512 || chinese.size() > 512 ||
                (source != "pinyin" && source != "english") ||
                !japanese_package_detail::parseWeight(weightField, weight)) return {};
            if (!words.empty() && words.back().weight < weight) sorted = false;
            auto &word = words.emplace_back();
            word.reading = reading;
            word.text = text;
            word.weight = weight;
            word.kana = kana;
            word.source = source;
            word.chinese = chinese;
        }
        if (!sorted) std::stable_sort(words.begin(), words.end(), [](const auto &a, const auto &b) {
            return a.weight > b.weight;
        });
#ifdef HARUKOTO_PERF03
        perf03::mark(perf03::themeParse);
#endif
        if (words.size() != count || std::any_of(words.begin(), words.end(), [](const auto &word) {
            return !validPackageUnicode(word.text) ||
                !validPackageUnicode(word.kana, true, true) || !validPackageUnicode(word.chinese, false, true);
        })) return {};
        for (auto &word : words) word.theme = true;
#ifdef HARUKOTO_PERF03
        perf03::mark(perf03::themeUnicode);
#endif
        return JapanesePackageSnapshot{std::string(generation, 32), std::move(words)};
    } catch (...) { return {}; }
}

inline std::vector<JapaneseWord> readEnabledJapanesePackages(const std::filesystem::path &root) noexcept {
    auto snapshot = readJapanesePackageSnapshot(root);
    return snapshot ? std::move(snapshot->words) : std::vector<JapaneseWord>{};
}
