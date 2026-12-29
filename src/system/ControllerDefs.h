// ControllerDefs.h - Port-added: the controllers the game knows, their default
// layout, and controller.ini, the file that keeps them.
//
// Shared with the launcher (its src/shared holds a copy: run its
// tools/sync_shared.py --write after a change), so both name the same buttons,
// recognise the same pads and read and write the file alike. No OS calls.
//
// Every backend reports a pad as the Marni mask (docs/GAMEPAD_INPUT.md), with
// the buttons in ONE order whatever the pad: bit 8 is the lower face button on
// all of them. The names in this code are the PlayStation's, by position: CROSS is
// A on an Xbox pad and B on a Switch one.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace padcfg {

// Bits of the Marni pad mask; the same as MarniXInput.h's MARNI_XI_BTN_*.
enum Button {
    CROSS = 8, CIRCLE, SQUARE, TRIANGLE, L1, R1, SELECT, START, L3, R3, L2, R2,
    BUTTON_END
};
const int kFirstButton = CROSS;
const int kButtonCount = BUTTON_END - CROSS;
const unsigned kButtonMask = ((1u << kButtonCount) - 1) << kFirstButton;

// In controller.ini a button is its number, pad_button_0 for bit 8: no maker's names.
inline std::string buttonToken(int bit) {
    return "pad_button_" + std::to_string(bit - kFirstButton);
}

enum Type {
    XBOX, DUALSHOCK3, DUALSHOCK4, DUALSENSE, SWITCH_PRO, STEAM_CONTROLLER, STEAM_DECK, GENERIC,
    TYPE_COUNT
};

struct TypeInfo {
    const char* id;                     // section of controller.ini
    const char* name;
    const char* labels[kButtonCount];   // what the pad has printed on it, in Button order
};

inline const TypeInfo& typeInfo(int type) {
    static const TypeInfo k[TYPE_COUNT] = {
        {"Xbox", "Xbox / XInput",
         {"A", "B", "X", "Y", "LB", "RB", "Back", "Start", "LS", "RS", "LT", "RT"}},
        {"DualShock3", "DualShock 3",
         {"Cross", "Circle", "Square", "Triangle", "L1", "R1", "Select", "Start", "L3", "R3", "L2", "R2"}},
        {"DualShock4", "DualShock 4",
         {"Cross", "Circle", "Square", "Triangle", "L1", "R1", "Share", "Options", "L3", "R3", "L2", "R2"}},
        {"DualSense", "DualSense",
         {"Cross", "Circle", "Square", "Triangle", "L1", "R1", "Create", "Options", "L3", "R3", "L2", "R2"}},
        {"SwitchPro", "Switch Pro",
         {"B", "A", "Y", "X", "L", "R", "Minus", "Plus", "LS", "RS", "ZL", "ZR"}},
        {"SteamController", "Steam Controller",
         {"A", "B", "X", "Y", "LB", "RB", "Back", "Start", "LS", "RS", "LT", "RT"}},
        {"SteamDeck", "Steam Deck",
         {"A", "B", "X", "Y", "L1", "R1", "View", "Menu", "L3", "R3", "L2", "R2"}},
        {"Generic", "Other controller",
         {"Cross", "Circle", "Square", "Triangle", "L1", "R1", "Select", "Start", "L3", "R3", "L2", "R2"}},
    };
    return k[type >= 0 && type < TYPE_COUNT ? type : GENERIC];
}

inline const char* buttonLabel(int type, int bit) {
    return bit >= kFirstButton && bit < BUTTON_END ? typeInfo(type).labels[bit - kFirstButton] : "";
}

inline bool sameText(const std::string& a, const char* b) {
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i) {
        const char x = a[i] >= 'a' && a[i] <= 'z' ? char(a[i] - 32) : a[i];
        const char y = b[i] >= 'a' && b[i] <= 'z' ? char(b[i] - 32) : b[i];
        if (x != y) return false;
    }
    return i == a.size() && !b[i];
}

inline int typeFromId(const std::string& id) {
    for (int t = 0; t < TYPE_COUNT; ++t)
        if (sameText(id, typeInfo(t).id)) return t;
    return -1;
}

// Moving is always the d-pad and the left stick, so it is not in here. The last
// four work while an item is examined, where the others keep their meaning.
enum Function {
    ACTION, RUN, CANCEL, AIM, INVENTORY, OPTIONS,
    TURN_RIGHT, TURN_LEFT, ZOOM_IN, ZOOM_OUT,
    PAD_FUNCTION_COUNT
};
inline bool isExamine(int function) { return function >= TURN_RIGHT; }

struct FunctionInfo {
    const char* key;      // in controller.ini
    int button;           // the default, on every pad
};
inline const FunctionInfo& functionInfo(int f) {
    static const FunctionInfo k[PAD_FUNCTION_COUNT] = {
        {"Action", CROSS},   {"Run", SQUARE},     {"Cancel", CIRCLE},
        {"Aim", R1},         {"Inventory", START}, {"Options", SELECT},
        {"ItemTurnRight", R1}, {"ItemTurnLeft", L1}, {"ItemZoomIn", R2}, {"ItemZoomOut", L2},
    };
    return k[f];
}

// The pad behind a USB vendor / product id, -1 when it is not a known one.
// `steamDeck`: running on one, where Steam shows its controls as a pad of its own.
inline int identify(unsigned vid, unsigned pid, bool steamDeck = false) {
    switch (vid) {
    case 0x045E: return XBOX;
    case 0x054C:
        switch (pid) {
        case 0x0268: return DUALSHOCK3;
        case 0x05C4: case 0x09CC: case 0x0BA0: return DUALSHOCK4;
        case 0x0CE6: case 0x0DF2: return DUALSENSE;
        }
        return -1;
    case 0x057E:   // Pro, Pro 2, and the Joy-Con grip / pair
        return pid == 0x2009 || pid == 0x2069 || pid == 0x200E || pid == 0x2008 ? SWITCH_PRO : -1;
    case 0x28DE:
        if (pid == 0x1205) return STEAM_DECK;
        if (pid == 0x11FF) return steamDeck ? STEAM_DECK : XBOX;   // Steam Input's virtual pad
        return STEAM_CONTROLLER;
    }
    return -1;
}

// Windows' joystick API gives a pad's buttons in the order of its own HID
// report. This puts them in Button order (from SDL's controller database).
struct HidOrder {
    signed char map[20];   // raw button -> mask bit; 0-3 are up/down/left/right; -1 none
    bool invertY;
};
inline const HidOrder& hidOrder(unsigned vid, unsigned pid, int type) {
    static const HidOrder sony = {{SQUARE, CROSS, CIRCLE, TRIANGLE, L1, R1, L2, R2, SELECT, START,
                                   L3, R3, -1, -1, -1, -1, -1, -1, -1, -1}, false};
    static const HidOrder ds3 = {{TRIANGLE, CIRCLE, CROSS, SQUARE, L2, R2, L1, R1, START, SELECT,
                                  L3, R3, -1, -1, -1, -1, -1, -1, -1, -1}, false};
    static const HidOrder nintendo = {{CROSS, CIRCLE, SQUARE, TRIANGLE, L1, R1, L2, R2, SELECT, START,
                                       L3, R3, -1, -1, -1, -1, -1, -1, -1, -1}, false};
    static const HidOrder pro2 = {{CROSS, CIRCLE, SQUARE, TRIANGLE, R1, R2, START, R3, 1, 3,
                                   2, 0, L1, L2, SELECT, L3, -1, -1, -1, -1}, true};
    static const HidOrder xbox = {{CROSS, CIRCLE, SQUARE, TRIANGLE, L1, R1, SELECT, START, L3, R3,
                                   -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}, false};
    if (vid == 0x057E && pid == 0x2069) return pro2;
    switch (type) {
    case XBOX: case STEAM_CONTROLLER: case STEAM_DECK: return xbox;
    case SWITCH_PRO: return nintendo;
    case DUALSHOCK3: return ds3;
    }
    return sony;   // what most other pads follow too
}
inline unsigned hidButtons(const HidOrder& order, unsigned raw) {
    unsigned mask = 0;
    for (int i = 0; i < 20; ++i)
        if ((raw & (1u << i)) && order.map[i] >= 0) mask |= 1u << order.map[i];
    return mask;
}

// ---------------------------------------------------------------------------
// controller.ini
// ---------------------------------------------------------------------------
struct Device {
    unsigned vid, pid;
    int type;
};

struct Config {
    unsigned buttons[TYPE_COUNT][PAD_FUNCTION_COUNT];   // mask of the buttons that do it
    std::vector<Device> devices;                    // the pads seen, and what each is

    Config() { for (int t = 0; t < TYPE_COUNT; ++t) reset(t); }

    void reset(int type) {
        for (int f = 0; f < PAD_FUNCTION_COUNT; ++f) buttons[type][f] = 1u << functionInfo(f).button;
    }

    // What the file says a pad is, -1 when it does not name it.
    int listed(unsigned vid, unsigned pid) const {
        for (const Device& d : devices)
            if (d.vid == vid && d.pid == pid) return d.type;
        return -1;
    }

    // What a pad is: the file's word, else its ids, else `fallback` (what the
    // API it came through suggests). An XInput pad can show up on the joystick
    // API first, as nothing in particular: that does not stick.
    int resolve(unsigned vid, unsigned pid, int fallback, bool steamDeck = false) const {
        const int is = listed(vid, pid);
        if (is >= 0 && (is != GENERIC || fallback == GENERIC)) return is;
        const int known = identify(vid, pid, steamDeck);
        return known >= 0 ? known : fallback;
    }

    // List a pad; false when there is nothing new. Steam's virtual pad stands for
    // whatever is behind it, so it is left out.
    bool note(unsigned vid, unsigned pid, int type) {
        if (vid == 0 || (vid == 0x28DE && pid == 0x11FF)) return false;
        for (Device& d : devices)
            if (d.vid == vid && d.pid == pid) {
                if (d.type == type || d.type != GENERIC) return false;
                d.type = type;
                return true;
            }
        devices.push_back(Device{vid, pid, type});
        return true;
    }

    // `function` on `bit` alone (-1 = on nothing). The function that had the
    // button takes the old one, so none is lost. The examine functions are a
    // set of their own: R1 aims in a room and turns an item.
    void bind(int type, int function, int bit) {
        unsigned* b = buttons[type];
        const unsigned now = bit < 0 ? 0 : 1u << bit, before = b[function];
        for (int f = 0; f < PAD_FUNCTION_COUNT; ++f) {
            if (f == function || isExamine(f) != isExamine(function) || !(b[f] & now)) continue;
            b[f] &= ~now;
            if (!b[f]) b[f] = before & ~now;
        }
        b[function] = now;
    }
};

inline std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

inline std::string buttonsText(unsigned mask) {
    std::string s;
    for (int b = kFirstButton; b < BUTTON_END; ++b)
        if (mask & (1u << b)) s += (s.empty() ? "" : ", ") + buttonToken(b);
    return s.empty() ? "NONE" : s;
}

// "pad_button_5, pad_button_4" -> mask; false when nothing in it is a button's name.
inline bool parseButtons(const std::string& text, unsigned* mask) {
    unsigned m = 0;
    bool known = false;
    for (size_t at = 0; at <= text.size();) {
        size_t end = text.find(',', at);
        if (end == std::string::npos) end = text.size();
        const std::string word = trimmed(text.substr(at, end - at));
        if (sameText(word, "NONE")) known = true;
        for (int b = kFirstButton; b < BUTTON_END; ++b)
            if (sameText(word, buttonToken(b).c_str())) { m |= 1u << b; known = true; }
        at = end + 1;
    }
    if (known) *mask = m;
    return known;
}

inline std::string deviceKey(unsigned vid, unsigned pid) {
    char s[16];
    snprintf(s, sizeof(s), "%04X:%04X", vid & 0xFFFF, pid & 0xFFFF);
    return s;
}

inline std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string l = text.substr(at, end - at);
        if (!l.empty() && l[l.size() - 1] == '\r') l.erase(l.size() - 1);
        lines.push_back(l);
        at = end + 1;
    }
    return lines;
}

// "[name]" -> name; false for any other line.
inline bool sectionName(const std::string& line, std::string* name) {
    const std::string l = trimmed(line);
    const size_t end = l.find(']');
    if (l.empty() || l[0] != '[' || end == std::string::npos) return false;
    *name = l.substr(1, end - 1);
    return true;
}
inline bool keyValue(const std::string& line, std::string* key, std::string* value) {
    const std::string l = trimmed(line);
    const size_t eq = l.find('=');
    if (l.empty() || l[0] == ';' || l[0] == '#' || eq == std::string::npos) return false;
    *key = trimmed(l.substr(0, eq));
    *value = trimmed(l.substr(eq + 1));
    return true;
}

// What the file does not say, or says wrongly, keeps its default.
inline Config parse(const std::string& text) {
    Config c;
    std::string section, key, value;
    for (const std::string& l : splitLines(text)) {
        if (sectionName(l, &section) || !keyValue(l, &key, &value)) continue;
        const int type = typeFromId(section);
        if (type >= 0) {
            for (int f = 0; f < PAD_FUNCTION_COUNT; ++f)
                if (sameText(key, functionInfo(f).key)) parseButtons(value, &c.buttons[type][f]);
        } else if (sameText(section, "Devices")) {
            unsigned vid, pid;
            const int is = typeFromId(value);
            if (is >= 0 && sscanf(key.c_str(), "%x:%x", &vid, &pid) == 2 && c.listed(vid, pid) < 0)
                c.devices.push_back(Device{vid, pid, is});
        }
    }
    return c;
}

inline void setLine(std::vector<std::string>* lines, const char* section, const std::string& key,
                    const std::string& value) {
    std::string name, k, v;
    bool inside = false;
    int end = -1;
    for (int i = 0; i < (int)lines->size(); ++i) {
        if (sectionName((*lines)[i], &name)) {
            inside = sameText(name, section);
            if (inside) end = i + 1;
        } else if (inside) {
            if (!trimmed((*lines)[i]).empty()) end = i + 1;
            if (keyValue((*lines)[i], &k, &v) && sameText(k, key.c_str())) {
                if (v != value) (*lines)[i] = key + "=" + value;
                return;
            }
        }
    }
    if (end < 0) {
        lines->push_back("");
        lines->push_back("[" + std::string(section) + "]");
        end = (int)lines->size();
    }
    lines->insert(lines->begin() + end, key + "=" + value);
}

// The file with `c` in it: comments and anything unknown in `text` stay.
inline std::string update(const std::string& text, const Config& c) {
    std::vector<std::string> lines = splitLines(text);
    if (lines.empty()) {
        static const char* const head[] = {
            "; controller.ini - the button layout of each kind of controller.",
            ";",
            "; Written by the game and the launcher; both read it, and comments are kept.",
            "; Buttons are numbered by position, the same on every controller:",
            ";   pad_button_   Xbox          PlayStation     Switch",
            ";   0             A             Cross           B",
            ";   1             B             Circle          A",
            ";   2             X             Square          Y",
            ";   3             Y             Triangle        X",
            ";   4 / 5         LB / RB       L1 / R1         L / R",
            ";   6 / 7         Back / Start  Select / Start  Minus / Plus",
            ";   8 / 9         left / right stick pressed in",
            ";   10 / 11       LT / RT       L2 / R2         ZL / ZR",
            "; NONE = no button. Several can do the same: Run=pad_button_2, pad_button_10",
            "; Moving is always the d-pad and the left stick ([Input] AnalogStick in",
            "; config.ini). The Item... lines are for examining an item in the inventory.",
        };
        for (const char* l : head) lines.push_back(l);
    }
    for (int t = 0; t < TYPE_COUNT; ++t)
        for (int f = 0; f < PAD_FUNCTION_COUNT; ++f)
            setLine(&lines, typeInfo(t).id, functionInfo(f).key, buttonsText(c.buttons[t][f]));
    bool devices = false;
    std::string name;
    for (const std::string& l : lines) devices |= sectionName(l, &name) && sameText(name, "Devices");
    if (!devices) {
        lines.push_back("");
        lines.push_back("[Devices]");
        lines.push_back("; Every controller seen, by USB vendor:product id, and the section it uses.");
        lines.push_back("; Name another section here if one was taken for the wrong kind.");
    }
    for (const Device& d : c.devices)
        setLine(&lines, "Devices", deviceKey(d.vid, d.pid), typeInfo(d.type).id);
    std::string out;
    for (const std::string& l : lines) out += l + "\n";
    return out;
}

}  // namespace padcfg
