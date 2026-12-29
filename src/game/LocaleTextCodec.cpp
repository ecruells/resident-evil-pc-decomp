// LocaleTextCodec.cpp - Port-added: locale text <-> glyph bytes (see LocaleTextCodec.h).
//
// The control bytes, as the message renderer reads them (UpdateMessageDisplay
// 0x004557b0 / message_render_chars 0x00456020, Rendering.cpp):
//
//   00        a blank cell (the space glyph)
//   01 N      end; N = 0 waits for a button, N > 0 dismisses after N frames
//   02        line break                                        "\n" / {br}
//   03 N      page break, N as for 01                           {page:N}
//   04 N      character delay                                   {speed:N}
//   05 N      text CLUT row                                     {color:N}
//   06 N      call item name N (0 = the selected item)          {name:N}
//   07        return from an item name                          {ret}
//   08        Yes/No; then the block handle_message_post_action
//             (0x00455fb0) reads: [count][yes action, arg] ... [no action,
//             arg] at +1+count - 3+count bytes, kept raw          {yesno}{x:..}
//   F8/F9/FA b  a glyph on the second texture rows / page
//   0C..F7    a glyph
//
// "05 01 06 00 05 00" - the selected item's name in the highlight colour,
// which STR()'s "\i" writes - reads as {item}.

#include "LocaleTextCodec.h"
#include "PrintText.h"   // pft_detail::encodeChar, kJpnGlyphs
#include <stdio.h>
#include <stdlib.h>

namespace {

typedef std::vector<unsigned char> Bytes;

// ---------------------------------------------------------------------------
// Characters
// ---------------------------------------------------------------------------
void PutUtf8(std::string& s, unsigned cp)
{
    if (cp < 0x80) {
        s += (char)cp;
    } else if (cp < 0x800) {
        s += (char)(0xC0 | (cp >> 6));
        s += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        s += (char)(0xE0 | (cp >> 12));
        s += (char)(0x80 | ((cp >> 6) & 0x3F));
        s += (char)(0x80 | (cp & 0x3F));
    } else {
        s += (char)(0xF0 | (cp >> 18));
        s += (char)(0x80 | ((cp >> 12) & 0x3F));
        s += (char)(0x80 | ((cp >> 6) & 0x3F));
        s += (char)(0x80 | (cp & 0x3F));
    }
}

// One of the glyphs the laboratory's kanji page takes the place of (its last
// twelve, 3C..47, are the same on both pages).
bool ReplacedInLab(const pft_detail::JpnGlyph& g)
{
    return !g.lab && g.n == 2 && g.b0 == 0xFA && g.b1 < 0x3C;
}

void EncodeChar(unsigned cp, const LtCharmap& map, Bytes& out)
{
    std::map<unsigned, Bytes>::const_iterator c = map.custom.find(cp);
    if (c != map.custom.end()) {
        out.insert(out.end(), c->second.begin(), c->second.end());
        return;
    }
    if (map.japanese) {
        // The long dash is drawn in two halves: "――" is F8 0E F8 0F.
        if (cp == 0x2015 || cp == 0x2014) {
            const size_t n = out.size();
            const bool second = n >= 2 && out[n - 2] == 0xF8 && out[n - 1] == 0x0E;
            out.push_back(0xF8);
            out.push_back(second ? 0x0F : 0x0E);
            return;
        }
        // The font's S. T. A. R. glyphs (used only to write S.T.A.R.S.).
        if (cp == 0xFF33) { out.push_back(0xF8); out.push_back(0x12); return; }   // fullwidth S
        if (cp == 0xFF34) { out.push_back(0xF8); out.push_back(0x13); return; }   // fullwidth T
        if (cp == 0xFF21) { out.push_back(0xF8); out.push_back(0x14); return; }   // fullwidth A
        if (cp == 0xFF32) { out.push_back(0xF8); out.push_back(0x15); return; }   // fullwidth R
        const int gi = pft_detail::jpnGlyphIndex(cp);
        // In the laboratory a character of the page it replaces has no glyph.
        if (gi >= 0 && !(map.lab && ReplacedInLab(pft_detail::kJpnGlyphs[gi]))) {
            out.push_back(pft_detail::kJpnGlyphs[gi].b0);
            if (pft_detail::kJpnGlyphs[gi].n > 1) out.push_back(pft_detail::kJpnGlyphs[gi].b1);
            return;
        }
    } else {
        // The quotes the USA font draws: an opening " (0x78, STR()'s "\o"),
        // the closing one (0x19, plain '"') and the apostrophe.
        if (cp == 0x201C) { out.push_back(0x78); return; }
        if (cp == 0x201D) { out.push_back(0x19); return; }
        if (cp == 0x2018 || cp == 0x2019) { out.push_back(0x3A); return; }
        if (cp == 0x00B7) { out.push_back(0x3C); return; }   // middle dot
        if (cp == '+') { out.push_back(0x7D); return; }
        if (cp == '=') { out.push_back(0x7E); return; }
        // The font's own S T A R letters (used only to write STARS), written fullwidth.
        if (cp == 0xFF33) { out.push_back(0x74); return; }   // fullwidth S
        if (cp == 0xFF34) { out.push_back(0x75); return; }   // fullwidth T
        if (cp == 0xFF21) { out.push_back(0x76); return; }   // fullwidth A
        if (cp == 0xFF32) { out.push_back(0x77); return; }   // fullwidth R
    }
    if (cp >= 0x20 && cp < 0x7F) {
        out.push_back(pft_detail::encodeChar((unsigned char)cp));
        return;
    }
    out.push_back(0x1B);   // '?', as STR() does for a character the font lacks
}

// Glyph bytes -> code point, for the decoder. Key: b0 for a one-byte glyph,
// b0 << 8 | b1 for a two-byte one.
struct Reverse {
    std::map<unsigned, unsigned> one;
    std::map<unsigned, unsigned> two;
};

void BuildReverse(const LtCharmap& map, Reverse& r)
{
    if (map.japanese) {
        // First code point wins where two share a glyph (',' and ';' are both
        // 0x17 in FONT.TIM): either encodes back to the same bytes.
        for (int i = 0; i < pft_detail::kJpnGlyphCount; i++) {
            const pft_detail::JpnGlyph& g = pft_detail::kJpnGlyphs[i];
            if (map.lab ? ReplacedInLab(g) : g.lab != 0) continue;
            if (g.n == 1) r.one.insert(std::make_pair((unsigned)g.b0, (unsigned)g.cp));
            else r.two.insert(std::make_pair(((unsigned)g.b0 << 8) | g.b1, (unsigned)g.cp));
        }
        r.one.insert(std::make_pair(0x19u, (unsigned)'"'));
        r.two.insert(std::make_pair(0xF812u, 0xFF33u));
        r.two.insert(std::make_pair(0xF813u, 0xFF34u));
        r.two.insert(std::make_pair(0xF814u, 0xFF21u));
        r.two.insert(std::make_pair(0xF815u, 0xFF32u));
    } else {
        // '/' before '\\' (both 0x38), '"' is the closing quote.
        static const char kOrder[] =
            " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!\",.:;?'()-/";
        for (const char* c = kOrder; *c != '\0'; c++) {
            r.one.insert(std::make_pair((unsigned)pft_detail::encodeChar((unsigned char)*c),
                                        (unsigned)(unsigned char)*c));
        }
        r.one.insert(std::make_pair(0x78u, 0x201Cu));
        r.one.insert(std::make_pair(0x3Cu, 0x00B7u));
        r.one.insert(std::make_pair(0x7Du, (unsigned)'+'));
        r.one.insert(std::make_pair(0x7Eu, (unsigned)'='));
        r.one.insert(std::make_pair(0x74u, 0xFF33u));
        r.one.insert(std::make_pair(0x75u, 0xFF34u));
        r.one.insert(std::make_pair(0x76u, 0xFF21u));
        r.one.insert(std::make_pair(0x77u, 0xFF32u));
    }
    // A locale's own glyphs take precedence.
    for (std::map<unsigned, Bytes>::const_iterator it = map.custom.begin();
         it != map.custom.end(); ++it) {
        if (it->second.size() == 1) r.one[it->second[0]] = it->first;
        else if (it->second.size() == 2) r.two[((unsigned)it->second[0] << 8) | it->second[1]] = it->first;
    }
}

// ---------------------------------------------------------------------------
// Tags
// ---------------------------------------------------------------------------
enum { HAS_END = 1, HAS_YESNO = 2, HAS_RET = 4 };

bool ParseNumber(const std::string& s, int& out)
{
    if (s.empty()) return false;
    char* stop = NULL;
    const long v = strtol(s.c_str(), &stop, 0);   // decimal, or 0x.. hex
    if (stop == s.c_str() || *stop != '\0' || v < 0 || v > 255) return false;
    out = (int)v;
    return true;
}

bool EncodeTag(const std::string& tag, Bytes& out, int& flags)
{
    std::string name = tag;
    std::string arg;
    const size_t colon = tag.find(':');
    if (colon != std::string::npos) {
        name = tag.substr(0, colon);
        arg = tag.substr(colon + 1);
    }
    int n = 0;
    const bool hasArg = !arg.empty();
    if (name == "br") { out.push_back(0x02); return true; }
    if (name == "page") {
        if (hasArg && !ParseNumber(arg, n)) return false;
        out.push_back(0x03); out.push_back((unsigned char)n); return true;
    }
    if (name == "speed" && ParseNumber(arg, n)) {
        out.push_back(0x04); out.push_back((unsigned char)n); return true;
    }
    if (name == "color" && ParseNumber(arg, n)) {
        out.push_back(0x05); out.push_back((unsigned char)n); return true;
    }
    if (name == "name") {
        if (hasArg && !ParseNumber(arg, n)) return false;
        out.push_back(0x06); out.push_back((unsigned char)n); return true;
    }
    if (name == "item") {
        const unsigned char seq[6] = { 0x05, 0x01, 0x06, 0x00, 0x05, 0x00 };
        out.insert(out.end(), seq, seq + 6);
        return true;
    }
    if (name == "ret") { out.push_back(0x07); flags |= HAS_RET; return true; }
    if (name == "yesno") { out.push_back(0x08); flags |= HAS_YESNO; return true; }
    if (name == "end") {
        if (hasArg && !ParseNumber(arg, n)) return false;
        out.push_back(0x01); out.push_back((unsigned char)n); flags |= HAS_END; return true;
    }
    if (name == "x") {
        size_t i = 0;
        bool any = false;
        while (i < arg.size()) {
            while (i < arg.size() && arg[i] == ' ') i++;
            size_t j = i;
            while (j < arg.size() && arg[j] != ' ') j++;
            if (j > i) {
                char* stop = NULL;
                const std::string hex = arg.substr(i, j - i);
                const long v = strtol(hex.c_str(), &stop, 16);
                if (*stop != '\0' || v < 0 || v > 255) return false;
                out.push_back((unsigned char)v);
                any = true;
            }
            i = j;
        }
        return any;
    }
    return false;
}

void AppendHex(std::string& s, const unsigned char* p, size_t n)
{
    s += "{x:";
    for (size_t i = 0; i < n; i++) {
        char b[4];
        snprintf(b, sizeof(b), i ? " %02X" : "%02X", p[i]);
        s += b;
    }
    s += "}";
}

void AppendTag(std::string& s, const char* name, int arg, bool omitZero)
{
    char b[24];
    if (omitZero && arg == 0) snprintf(b, sizeof(b), "{%s}", name);
    else snprintf(b, sizeof(b), "{%s:%d}", name, arg);
    s += b;
}

}  // namespace

bool LtRoomIsLab(const std::string& mode, const std::string& stage, const std::string& room)
{
    if (mode == "saturn" && stage == "stage8") {
        // The Battle Game's arenas 12-15 are copies of laboratory rooms.
        return room.size() == 8 && room[6] >= 'c' && room[6] <= 'f';
    }
    // Stage 5, and its ADVANCED rooms in the Director's Cut (STAGE8-E = 1-7).
    return stage == "stage5" || (mode == "dc" && stage == "stagec");
}

bool LtGlobalIsLab(int index)
{
    return index == 12 || index == 17;
}

bool LtEncode(const std::string& text, LtKind kind, const LtCharmap& map,
              std::vector<unsigned char>& out, std::string* error)
{
    out.clear();
    int flags = 0;
    const unsigned char* s = (const unsigned char*)text.c_str();
    const unsigned char* e = s + text.size();
    while (s < e) {
        unsigned c = *s;
        if (c == '\n') { out.push_back(0x02); s++; continue; }
        if (c == '\r') { s++; continue; }
        if (c == '{') {
            const unsigned char* close = s + 1;
            while (close < e && *close != '}') close++;
            if (close >= e) {
                if (error) *error = "unclosed '{'";
                return false;
            }
            const std::string tag((const char*)s + 1, (size_t)(close - s - 1));
            if (!EncodeTag(tag, out, flags)) {
                if (error) *error = "bad tag {" + tag + "}";
                return false;
            }
            s = close + 1;
            continue;
        }
        unsigned cp = c;
        int extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        s++;
        for (int k = 0; k < extra && s < e; k++, s++) cp = (cp << 6) | (*s & 0x3Fu);
        EncodeChar(cp, map, out);
    }
    if (kind == LT_NAME) {
        if (!(flags & HAS_RET)) out.push_back(0x07);
        out.push_back(0x01);
        out.push_back(0x00);
    } else if (!(flags & (HAS_END | HAS_YESNO))) {
        out.push_back(0x01);
        out.push_back(0x00);
    }
    // The static tables leave zero padding after every string, and the yes/no
    // block and the 01 operand can read into it.
    out.push_back(0x00);
    out.push_back(0x00);
    return true;
}

std::string LtDecode(const unsigned char* p, size_t avail, LtKind kind, const LtCharmap& map,
                     size_t* used)
{
    Reverse rev;
    BuildReverse(map, rev);

    std::string s;
    size_t i = 0;
    size_t rawStart = 0;
    size_t rawLen = 0;
    // Consecutive unmapped bytes share one {x:..}.
    #define FLUSH_RAW() do { if (rawLen) { AppendHex(s, p + rawStart, rawLen); rawLen = 0; } } while (0)
    #define RAW(at, n) do { if (rawLen && rawStart + rawLen == (at)) rawLen += (n); \
                            else { FLUSH_RAW(); rawStart = (at); rawLen = (n); } } while (0)

    while (i < avail) {
        const unsigned char b = p[i];
        const unsigned char next = (i + 1 < avail) ? p[i + 1] : 0;
        if (kind == LT_NAME && b == 0x07) {
            FLUSH_RAW();
            i++;
            if (i < avail && p[i] == 0x01) i++;
            break;
        }
        switch (b) {
        case 0x01:
            FLUSH_RAW();
            if (next != 0) AppendTag(s, "end", next, false);
            i += 2;
            goto done;
        case 0x02:
            FLUSH_RAW(); s += '\n'; i++; continue;
        case 0x03:
            FLUSH_RAW(); AppendTag(s, "page", next, true); i += 2; continue;
        case 0x04:
            FLUSH_RAW(); AppendTag(s, "speed", next, false); i += 2; continue;
        case 0x05:
            FLUSH_RAW();
            if (i + 5 < avail && p[i + 1] == 0x01 && p[i + 2] == 0x06 && p[i + 3] == 0x00 &&
                p[i + 4] == 0x05 && p[i + 5] == 0x00) {
                s += "{item}";
                i += 6;
            } else {
                AppendTag(s, "color", next, false);
                i += 2;
            }
            continue;
        case 0x06:
            FLUSH_RAW(); AppendTag(s, "name", next, true); i += 2; continue;
        case 0x07:
            FLUSH_RAW(); s += "{ret}"; i++; continue;
        case 0x08: {
            FLUSH_RAW();
            s += "{yesno}";
            i++;
            size_t block = (i < avail) ? 3u + p[i] : 0u;
            if (block > avail - i) block = avail - i;
            if (block) AppendHex(s, p + i, block);
            i += block;
            goto done;
        }
        default:
            break;
        }
        if (map.japanese && b == 0xF8 && next == 0x0E && i + 3 < avail && p[i + 2] == 0xF8 &&
            p[i + 3] == 0x0F) {
            FLUSH_RAW();
            PutUtf8(s, 0x2015);
            PutUtf8(s, 0x2015);
            i += 4;
            continue;
        }
        if (b == 0xF8 || b == 0xF9 || b == 0xFA) {
            std::map<unsigned, unsigned>::const_iterator g = rev.two.find(((unsigned)b << 8) | next);
            if (g != rev.two.end() && i + 1 < avail) {
                FLUSH_RAW(); PutUtf8(s, g->second);
            } else {
                RAW(i, (i + 1 < avail) ? 2u : 1u);
            }
            i += 2;
            continue;
        }
        std::map<unsigned, unsigned>::const_iterator g = rev.one.find(b);
        if (b >= 0x0C || b == 0x00) {
            if (g != rev.one.end()) {
                FLUSH_RAW(); PutUtf8(s, g->second);
            } else {
                RAW(i, 1u);
            }
        } else {
            RAW(i, 1u);   // 09..0B: no glyph in a message stream
        }
        i++;
    }
done:
    FLUSH_RAW();
    #undef RAW
    #undef FLUSH_RAW
    if (i > avail) i = avail;
    if (used) *used = i;
    return s;
}
