// Black & Bruised: the PC options menu inside the game. F10, or both sticks pressed in, opens it over the picture;
// the game waits meanwhile (bnb_live::paused) and sees an untouched controller. Every change shows at once and is saved
// to settings.ini (the file the launcher edits too) when the menu closes. Drawn with raylib in the presenter's host
// overlay, on the window thread.
#include "raylib.h"
#include "rlgl.h"
#include "ps2_host_overlay.h"
#include "ps2_runtime.h"
#include "runtime/bnb_live_options.h"
#include "runtime/ps2_switches.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>

void bnbDrawButtonPrompts(const ps2_host_overlay::Frame &f); // button_prompts.cpp
void bnbSetPromptStyle(const std::string &style);
int ps2HudMode(); // gs_hw_backend.cpp: 0 soft, 1 sharp, 2 hd

namespace
{
namespace fs = std::filesystem;

// the launcher's colours
const Color ACCENT{255, 106, 0, 255}, ACCENT_HOT{255, 150, 50, 255}, CREAM{252, 240, 224, 255}, INKC{20, 14, 10, 255};
const Color PANEL{30, 22, 30, 245}, MUTED{176, 160, 150, 255}, TEXTC{246, 238, 228, 255};
Color withA(Color c, float a) { return Color{c.r, c.g, c.b, static_cast<unsigned char>(std::clamp(a, 0.0f, 1.0f) * c.a)}; }

struct Option
{
    std::string key, label;
    std::vector<std::pair<std::string, std::string>> values; // stored value, shown text
    std::string def, desc;
    std::function<void(const std::string &)> apply;          // empty: used from the next start
};

fs::path g_file;
std::map<std::string, std::string> g_values, g_changed;
std::string g_startFps;
bool g_open = false, g_quitArmed = false, g_blockUntilRelease = false;
int g_sel = 0;
float g_fade = 0.0f;
double g_savedUntil = 0.0;
bool g_saveFailed = false;
Font g_font{};

void setEnv(const char *name, const std::string &value)
{
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}
std::function<void(const std::string &)> graphics(const char *env)
{
    return [env](const std::string &v) { setEnv(env, v); bnb_live::graphicsSerial.fetch_add(1, std::memory_order_release); };
}
void setVolume(const std::string &v)
{
    static const char *mute = std::getenv("PS3_AUDIO_MUTE"); // test runs stay silent
    if (!(mute && mute[0] == '1') && IsAudioDeviceReady())
        SetMasterVolume(std::clamp(static_cast<float>(std::atoi(v.c_str())) / 100.0f, 0.0f, 1.0f));
}

const std::vector<Option> &options()
{
    static const std::vector<Option> o = {
        {"display", "Display", {{"windowed", "Windowed"}, {"borderless", "Borderless"}, {"exclusive", "Fullscreen"}}, "windowed",
         "How the game fills your screen.",
         [](const std::string &v) { bnb_live::displayRequest = v == "exclusive" ? 2 : v == "borderless" ? 1 : 0; }},
        {"widescreen", "Aspect ratio", {{"off", "4:3"}, {"on", "16:9"}}, "off", "16:9 shows more of the arena in fights.",
         [](const std::string &v) { ps2_switches::set("widescreen", v == "on"); }},
        {"widescreen_menus", "Widescreen menus", {{"on", "On"}, {"off", "Off"}}, "on",
         "With 16:9: menu backgrounds fill the screen too. Pictures and text keep their shape.",
         [](const std::string &v) { ps2_switches::set("ws_menus", v == "on"); }},
        {"resolution", "Resolution", {{"auto", "Auto"}, {"native", "Native 448p"}, {"720p", "720p"}, {"1080p", "1080p"}, {"1440p", "1440p"}, {"4k", "4K"}, {"lowest", "Lowest"}}, "auto",
         "How sharp the game is drawn. Auto fits your monitor.", graphics("TEKKEN4_INTERNAL_RES")},
        {"antialiasing", "Anti-aliasing", {{"off", "Off"}, {"fxaa", "FXAA"}, {"ssaa2", "SSAA 2x"}, {"ssaa2+fxaa", "SSAA 2x + FXAA"}}, "fxaa",
         "Smooths jagged edges. SSAA looks best and costs the most.", graphics("TEKKEN4_AA")},
        {"anisotropic", "Texture filtering", {{"off", "Off"}, {"2", "2x"}, {"4", "4x"}, {"8", "8x"}, {"16", "16x"}}, "4",
         "Keeps the ring canvas sharp at an angle.", graphics("TEKKEN4_ANISO")},
        {"hud", "HUD", {{"hd", "HD"}, {"soft", "Soft"}, {"sharp", "Sharp"}}, "hd", "How health bars, icons and text are scaled up.",
         graphics("TEKKEN4_HUD")},
        {"scaling", "Window scaling", {{"area", "Smooth"}, {"sharp", "Sharp"}, {"bilinear", "Bilinear"}, {"nearest", "Pixelated"}}, "area",
         "How the finished picture is fitted to your window.",
         [](const std::string &v) { bnb_live::windowFilter = v == "sharp" ? 1 : v == "bilinear" ? 2 : v == "nearest" ? 3 : 0; }},
        {"framerate", "Frame rate", {{"60", "60 FPS"}, {"50", "50 FPS (PAL)"}}, "60",
         "60 is the smooth NTSC timing, 50 the original PAL speed. Changes at the next start.", nullptr},
        {"volume", "Volume", {{"0", "Off"}, {"10", "10%"}, {"20", "20%"}, {"30", "30%"}, {"40", "40%"}, {"50", "50%"}, {"60", "60%"}, {"70", "70%"}, {"80", "80%"}, {"90", "90%"}, {"100", "100%"}}, "100",
         "Everything the game plays: music, voices and movies.", setVolume},
        {"launcher_glyphs", "Button prompts", {{"auto", "Auto"}, {"xbox", "Xbox"}, {"playstation", "PlayStation"}, {"nintendo", "Nintendo"}, {"keyboard", "Keyboard"}}, "auto",
         "The button symbols the game shows. Auto follows your controller.", [](const std::string &v) { bnbSetPromptStyle(v); }},
    };
    return o;
}
int valueIndex(const Option &o)
{
    const auto it = g_values.find(o.key);
    for (const std::string &want : {it == g_values.end() ? o.def : it->second, o.def})
        for (size_t i = 0; i < o.values.size(); ++i)
            if (o.values[i].first == want)
                return static_cast<int>(i);
    return 0;
}

// Only the lines of the changed settings are touched; the rest of settings.ini (comments, the disc) stays as it is.
bool save()
{
    std::vector<std::string> lines;
    {
        std::ifstream in(g_file, std::ios::binary);
        for (std::string line; std::getline(in, line);)
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            lines.push_back(line);
        }
    }
    auto left = g_changed;
    for (std::string &line : lines)
    {
        const std::string body = line.substr(0, line.find('#'));
        const size_t eq = body.find('=');
        if (eq == std::string::npos)
            continue;
        std::string k = body.substr(0, eq);
        k.erase(std::remove_if(k.begin(), k.end(), [](unsigned char c) { return std::isspace(c); }), k.end());
        for (char &c : k) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (const auto it = g_changed.find(k); it != g_changed.end())
        {
            line = k + " = " + it->second;
            left.erase(k);
        }
    }
    for (const auto &[k, v] : left)
        lines.push_back(k + " = " + v);
    const fs::path tmp = fs::path(g_file).concat(".tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        for (const std::string &l : lines)
            f << l << "\n";
        f.flush();
        if (!f)
            return false;
    }
    std::error_code ec;
    fs::rename(tmp, g_file, ec);
    if (ec)
        fs::remove(tmp);
    return !ec;
}

void setOpen(bool open)
{
    if (open == g_open)
        return;
    g_open = open;
    g_quitArmed = false;
    if (open)
    {
        // what the F8 / F9 / F11 keys changed since the start
        g_values["widescreen"] = ps2_switches::get("widescreen") ? "on" : "off";
        const int hud = ps2HudMode(), mode = bnb_live::displayMode.load();
        g_values["hud"] = hud == 0 ? "soft" : hud == 1 ? "sharp" : "hd";
        setEnv("TEKKEN4_HUD", g_values["hud"]);
        g_values["display"] = mode == 2 ? "exclusive" : mode == 1 ? "borderless" : "windowed";
        bnb_live::inputBlocked = true;
        bnb_live::paused = true;
    }
    else
    {
        bnb_live::paused = false;
        g_blockUntilRelease = true; // the button that closed the menu must not reach the game
        if (!g_changed.empty())
        {
            g_saveFailed = !save();
            if (!g_saveFailed)
                g_changed.clear();
            g_savedUntil = GetTime() + 2.5;
        }
    }
    std::fprintf(stderr, "[pc-menu] %s\n", open ? "open" : g_saveFailed ? "closed, settings.ini NOT saved" : "closed");
}

void change(const Option &o, int dir)
{
    const int n = static_cast<int>(o.values.size());
    const int now = valueIndex(o);
    const int next = o.key == "volume" ? std::clamp(now + dir, 0, n - 1) : (now + dir + n) % n;
    if (next == now)
        return;
    const std::string &v = o.values[static_cast<size_t>(next)].first;
    g_values[o.key] = g_changed[o.key] = v;
    if (o.apply)
        o.apply(v);
    std::fprintf(stderr, "[pc-menu] %s = %s\n", o.key.c_str(), v.c_str());
    // Let the game draw a few pictures so the change shows behind the menu: the graphics settings are read at one
    // picture, the next one is drawn with them, and it reaches the window through two buffers.
    if (o.apply && o.key != "display" && o.key != "volume")
        bnb_live::pausedSteps = 6;
}

// ---- input: held keys and buttons, turned into presses here (raylib's IsKeyPressed is per poll, and the presenter
// polls several times a picture) ----
enum Act { Up, Down, Left, Right, Ok, Back, Toggle, ActCount };
std::array<bool, ActCount> g_held{};
std::array<double, ActCount> g_repeat{};
bool heldNow(Act a)
{
    const auto key = [](std::initializer_list<int> ks) { return std::any_of(ks.begin(), ks.end(), [](int k) { return IsKeyDown(k); }); };
    bool pad = false;
    for (int i = 0; i < 4 && !pad; ++i)
    {
        if (!IsGamepadAvailable(i))
            continue;
        const auto b = [i](int button) { return IsGamepadButtonDown(i, button); };
        const float x = GetGamepadAxisMovement(i, GAMEPAD_AXIS_LEFT_X), y = GetGamepadAxisMovement(i, GAMEPAD_AXIS_LEFT_Y);
        switch (a)
        {
        case Up: pad = b(GAMEPAD_BUTTON_LEFT_FACE_UP) || y < -0.6f; break;
        case Down: pad = b(GAMEPAD_BUTTON_LEFT_FACE_DOWN) || y > 0.6f; break;
        case Left: pad = b(GAMEPAD_BUTTON_LEFT_FACE_LEFT) || x < -0.6f; break;
        case Right: pad = b(GAMEPAD_BUTTON_LEFT_FACE_RIGHT) || x > 0.6f; break;
        case Ok: pad = b(GAMEPAD_BUTTON_RIGHT_FACE_DOWN); break;
        case Back: pad = b(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT); break;
        case Toggle: pad = b(GAMEPAD_BUTTON_LEFT_THUMB) && b(GAMEPAD_BUTTON_RIGHT_THUMB); break;
        default: break;
        }
    }
    switch (a)
    {
    case Up: return pad || key({KEY_UP, KEY_W});
    case Down: return pad || key({KEY_DOWN, KEY_S});
    case Left: return pad || key({KEY_LEFT, KEY_A});
    case Right: return pad || key({KEY_RIGHT, KEY_D});
    case Ok: return pad || (key({KEY_ENTER, KEY_SPACE}) && !key({KEY_LEFT_ALT, KEY_RIGHT_ALT}));
    case Back: return pad || key({KEY_ESCAPE, KEY_BACKSPACE});
    case Toggle: return pad || key({KEY_F10});
    default: return false;
    }
}
bool pressed(Act a, bool repeats)
{
    const bool was = g_held[a], is = heldNow(a);
    g_held[a] = is;
    const double t = GetTime();
    if (is && !was)
    {
        g_repeat[a] = t + 0.4;
        return true;
    }
    if (is && repeats && t >= g_repeat[a])
    {
        g_repeat[a] = t + 0.11;
        return true;
    }
    return false;
}

void label(const std::string &s, float x, float y, float size, Color c, int align = 0) // 0 left, 1 centre, 2 right
{
    const float w = MeasureTextEx(g_font, s.c_str(), size, 0).x;
    DrawTextEx(g_font, s.c_str(), {x - (align == 1 ? w / 2 : align == 2 ? w : 0), y}, size, 0, c);
}
void arrow(float x, float y, float s, int dir, Color c)
{
    const Vector2 tip{x + dir * s, y}, a{x - dir * s * 0.6f, y - s}, b{x - dir * s * 0.6f, y + s};
    if (dir > 0) DrawTriangle(a, b, tip, c); else DrawTriangle(tip, b, a, c);
}
void ensureFont()
{
    if (g_font.texture.id)
        return;
    for (const char *f : {"C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"})
        if (FileExists(f))
        {
            g_font = LoadFontEx(f, 72, nullptr, 0);
            if (g_font.texture.id) break;
        }
    if (!g_font.texture.id)
        g_font = GetFontDefault();
    else
    {
        GenTextureMipmaps(&g_font.texture);
        SetTextureFilter(g_font.texture, TEXTURE_FILTER_TRILINEAR);
    }
}
void hint(const std::string &s, float alpha, const ps2_host_overlay::Frame &f)
{
    const float u = std::max(0.45f, f.screenH / 1080.0f), size = 28 * u;
    const float w = MeasureTextEx(g_font, s.c_str(), size, 0).x + 44 * u;
    const Rectangle r{(f.screenW - w) / 2, 38 * u, w, 50 * u};
    DrawRectangleRounded(r, 0.5f, 12, withA(PANEL, alpha));
    DrawRectangleRoundedLinesEx(r, 0.5f, 12, 2 * u, withA(ACCENT, alpha));
    label(s, r.x + w / 2, r.y + 10 * u, size, withA(TEXTC, alpha), 1);
}

void drawMenu(PS2Runtime &rt, const ps2_host_overlay::Frame &f)
{
    const std::vector<Option> &opts = options();
    const int rows = static_cast<int>(opts.size()) + 2; // + back to game, quit
    const int backRow = rows - 2, quitRow = rows - 1;

    // layout in 1080-line units, whole inside any window
    const float W = 860, rowH = 56, top = 112, H = top + rows * rowH + 104;
    const float u = std::min(f.screenH * 0.94f / H, f.screenW * 0.94f / W);
    const float x0 = (f.screenW - W * u) / 2, y0 = (f.screenH - H * u) / 2;
    const auto rowRect = [&](int i) { return Rectangle{x0 + 26 * u, y0 + (top + i * rowH) * u, (W - 52) * u, (rowH - 6) * u}; };

    int turn = 0;
    bool ok = pressed(Ok, false);
    const bool back = pressed(Back, false);
    const int before = g_sel;
    if (pressed(Up, true)) g_sel = (g_sel + rows - 1) % rows;
    if (pressed(Down, true)) g_sel = (g_sel + 1) % rows;
    if (pressed(Left, true)) turn = -1;
    if (pressed(Right, true)) turn = 1;
    // mouse: hover selects, a click on the left arrow goes back, anywhere else on the row forward
    static Vector2 lastMouse{-1, -1};
    static bool mouseWas = false;
    const Vector2 m = GetMousePosition();
    const bool mouseIs = IsMouseButtonDown(MOUSE_BUTTON_LEFT), click = mouseIs && !mouseWas;
    mouseWas = mouseIs;
    const bool moved = lastMouse.x >= 0 && (std::fabs(m.x - lastMouse.x) + std::fabs(m.y - lastMouse.y)) > 1.0f;
    lastMouse = m;
    if (moved || click)
        for (int i = 0; i < rows; ++i)
            if (CheckCollisionPointRec(m, rowRect(i)))
            {
                g_sel = i;
                if (click)
                {
                    if (i >= backRow) ok = true;
                    else turn = m.x < x0 + 500 * u ? -1 : 1;
                }
            }
    if (g_sel != before)
        g_quitArmed = false;
    if (g_sel < backRow)
    {
        if (ok) turn = 1;
        if (turn) change(opts[static_cast<size_t>(g_sel)], turn);
    }
    else if (ok && g_sel == backRow)
        return setOpen(false);
    else if (ok && g_sel == quitRow)
    {
        if (g_quitArmed)
        {
            setOpen(false);
            rt.requestStop();
            return;
        }
        g_quitArmed = true;
    }
    if (back)
        return setOpen(false);

    DrawRectangle(0, 0, f.screenW, f.screenH, withA(BLACK, 0.45f * g_fade));
    const Rectangle p{x0, y0, W * u, H * u};
    const auto grow = [&](float d) { return Rectangle{p.x - d * u, p.y - d * u, p.width + 2 * d * u, p.height + 2 * d * u}; };
    DrawRectangleRounded(grow(9), 0.05f, 12, withA(CREAM, g_fade));
    DrawRectangleRounded(grow(4), 0.045f, 12, withA(INKC, g_fade));
    DrawRectangleRounded(p, 0.04f, 12, withA(PANEL, g_fade));
    label("PC OPTIONS", x0 + 40 * u, y0 + 24 * u, 60 * u, withA(ACCENT, g_fade));
    label("Game paused", x0 + (W - 40) * u, y0 + 46 * u, 26 * u, withA(MUTED, g_fade), 2);

    for (int i = 0; i < rows; ++i)
    {
        const Rectangle r = rowRect(i);
        const bool sel = i == g_sel;
        if (sel)
            DrawRectangleRounded(r, 0.3f, 8, withA(ACCENT, g_fade));
        const float ty = r.y + (r.height - 32 * u) / 2;
        const Color c = withA(sel ? INKC : TEXTC, g_fade);
        if (i >= backRow)
        {
            label(i == backRow ? "Back to game" : g_quitArmed ? "Quit now? Unsaved progress is lost" : "Quit to desktop", r.x + 18 * u, ty, 32 * u, c);
            continue;
        }
        const Option &o = opts[static_cast<size_t>(i)];
        const int v = valueIndex(o);
        label(o.label, r.x + 18 * u, ty, 32 * u, c);
        const float cx = x0 + 640 * u, cy = r.y + r.height / 2;
        label(o.values[static_cast<size_t>(v)].second, cx, ty, 32 * u, sel ? c : withA(ACCENT_HOT, g_fade), 1);
        if (sel)
        {
            const bool ends = o.key == "volume";
            if (!ends || v > 0) arrow(cx - 160 * u, cy, 11 * u, -1, c);
            if (!ends || v + 1 < static_cast<int>(o.values.size())) arrow(cx + 160 * u, cy, 11 * u, 1, c);
        }
    }
    std::string note = g_sel == backRow ? "Settings are saved when you go back." : g_sel == quitRow ? "Closes ReBruised." : opts[static_cast<size_t>(g_sel)].desc;
    if (g_sel < backRow && opts[static_cast<size_t>(g_sel)].key == "framerate" && g_values["framerate"] != g_startFps)
        note = "Restart the game to use the new frame rate.";
    if (g_sel < backRow && opts[static_cast<size_t>(g_sel)].key == "widescreen_menus" && g_values["widescreen"] != "on")
        note = "Only used with the 16:9 aspect ratio.";
    label(note, x0 + W * u / 2, y0 + (H - 82) * u, 26 * u, withA(TEXTC, g_fade), 1);
    label(IsGamepadAvailable(0) ? "D-pad: choose and change     B: back to game" : "Arrow keys: choose and change     Esc: back to game",
          x0 + W * u / 2, y0 + (H - 44) * u, 22 * u, withA(MUTED, g_fade), 1);
}

void overlay(PS2Runtime &rt, const ps2_host_overlay::Frame &f, void *)
{
    static bool first = true;
    if (first)
    {
        first = false;
        ensureFont();
        for (const Option &o : options())
            if (o.key == "volume")
                setVolume(o.values[static_cast<size_t>(valueIndex(o))].first);
    }
    bnbDrawButtonPrompts(f);

    const bool toggle = pressed(Toggle, false);
    if (toggle)
        setOpen(!g_open);
    if (g_blockUntilRelease && !g_open)
    {
        bool any = false;
        for (int a = 0; a < ActCount; ++a)
            any = any || heldNow(static_cast<Act>(a));
        if (!any)
        {
            g_blockUntilRelease = false;
            bnb_live::inputBlocked = false;
        }
    }
    else if (g_open)
        g_blockUntilRelease = false;
    g_fade = std::clamp(g_fade + (g_open ? 1.0f : -1.0f) * GetFrameTime() * 9.0f, 0.0f, 1.0f);
    if (g_open)
    {
        if (toggle) // keys already held when the menu opened are not presses
            for (int a = 0; a < ActCount; ++a)
                g_held[static_cast<size_t>(a)] = heldNow(static_cast<Act>(a));
        drawMenu(rt, f);
        return;
    }
    const double t = GetTime();
    if (t < g_savedUntil)
        hint(g_saveFailed ? "Could not save settings.ini" : "Settings saved", static_cast<float>(std::min(1.0, (g_savedUntil - t) * 2)), f);
    else if (t > 1.0 && t < 7.0)
        hint("PC options: F10, or press both sticks in", static_cast<float>(std::min({1.0, (t - 1.0) * 2, (7.0 - t) * 2})), f);
}
} // namespace

// main.cpp: before the runtime opens its window. `values` as read from settings.ini.
void bnbInstallPcMenu(const std::filesystem::path &settingsFile, const std::map<std::string, std::string> &values)
{
    g_file = settingsFile;
    g_values = values;
    for (const Option &o : options())
        g_values[o.key] = o.values[static_cast<size_t>(valueIndex(o))].first;
    g_startFps = g_values["framerate"];
    ps2_host_overlay::set(&overlay, nullptr);
}
