// test_locale_codec.cpp - round-trips every shipped room message through the
// locale text codec (src/game/LocaleTextCodec.cpp): bytes -> JSON text ->
// bytes must give back the original bytes, for every message of every RDT.
//
// Build (from a VS x86 prompt, repo root):
//   cl /nologo /EHsc /std:c++17 /Isrc tests\test_locale_codec.cpp
//      src\game\LocaleTextCodec.cpp /Fe:test_locale_codec.exe
// Run:
//   test_locale_codec <tree> [--jpn] [--show N]
// e.g. test_locale_codec assets/USA, test_locale_codec assets/JPN --jpn
// Exit code 0 = every message round-trips.
#include "game/LocaleTextCodec.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <stdio.h>
#include <string.h>

namespace fs = std::filesystem;

static unsigned u16(const std::vector<unsigned char>& d, size_t at)
{
    return at + 1 < d.size() ? (unsigned)(d[at] | (d[at + 1] << 8)) : 0;
}

static unsigned u32(const std::vector<unsigned char>& d, size_t at)
{
    return at + 3 < d.size() ? (unsigned)(d[at] | (d[at + 1] << 8) | (d[at + 2] << 16) |
                                          ((unsigned)d[at + 3] << 24))
                             : 0;
}

static std::string lower(std::string s)
{
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: test_locale_codec <tree> [--jpn] [--show N]\n");
        return 2;
    }
    LtCharmap map;
    // The Japanese laboratory rooms have a kanji page of their own.
    const std::string tree = lower(fs::path(argv[1]).filename().u8string());
    const std::string mode = tree.rfind("saturn", 0) == 0 ? "saturn" : tree == "dc" ? "dc" : "standard";
    int show = 0;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--jpn") == 0) map.japanese = true;
        else if (strcmp(argv[i], "--show") == 0 && i + 1 < argc) show = atoi(argv[++i]);
    }

    int rooms = 0, messages = 0, failures = 0, shown = 0;
    std::vector<fs::path> files;
    try {
        for (const fs::directory_entry& e : fs::recursive_directory_iterator(argv[1])) {
            if (!e.is_regular_file()) continue;
            std::wstring wext = e.path().extension().wstring();
            if (wext.size() == 4 && (wext[1] | 0x20) == 'r' && (wext[2] | 0x20) == 'd' &&
                (wext[3] | 0x20) == 't') {
                files.push_back(e.path());
            }
        }
    } catch (const std::exception& ex) {
        fprintf(stderr, "walking %s: %s\n", argv[1], ex.what());
        return 2;
    }
    for (const fs::path& path : files) {
        std::ifstream f(path, std::ios::binary);
        std::vector<unsigned char> d((std::istreambuf_iterator<char>(f)),
                                     std::istreambuf_iterator<char>());
        const unsigned base = u32(d, 0x74);
        if (base == 0 || base >= d.size()) continue;
        const unsigned count = u16(d, base) / 2;
        if (count == 0 || count > 64) continue;
        rooms++;
        std::vector<unsigned> starts;
        for (unsigned k = 0; k < count; k++) starts.push_back(base + u16(d, base + k * 2));
        for (unsigned k = 0; k < count; k++) {
            const size_t at = starts[k];
            if (at >= d.size()) continue;
            size_t limit = d.size();
            for (unsigned other : starts) {
                if (other > at && other < limit) limit = other;
            }
            const size_t avail = limit - at;
            map.lab = LtRoomIsLab(mode, lower(path.parent_path().filename().u8string()),
                                  lower(path.stem().u8string()));
            size_t used = 0;
            const std::string text = LtDecode(&d[at], avail, LT_MESSAGE, map, &used);
            std::vector<unsigned char> back;
            std::string err;
            bool ok = LtEncode(text, LT_MESSAGE, map, back, &err) && back.size() >= used &&
                      memcmp(back.data(), &d[at], used) == 0;
            messages++;
            if (!ok) {
                failures++;
                if (shown < 10) {
                    shown++;
                    printf("MISMATCH %s msg %u: %s\n", path.u8string().c_str(), k, err.c_str());
                }
            } else if (shown < show) {
                shown++;
                printf("%s #%u: %s\n", path.filename().u8string().c_str(), k, text.c_str());
            }
        }
    }
    printf("%d rooms, %d messages, %d mismatches\n", rooms, messages, failures);
    return failures == 0 && messages > 0 ? 0 : 1;
}
