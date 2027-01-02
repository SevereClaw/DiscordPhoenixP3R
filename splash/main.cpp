// Usage: splash.exe BUILDS_DIRECTORY [--ready | --replace | --unthemed | --menu] [OPTIONS OF THE LAUNCHER]
// Plays the opening animation until a window of a program inside BUILDS_DIRECTORY appears.
// Then stays until that program ends, and plays a transition whenever it opens another page.
// Now and then it lets the launcher update in the background, which starts this program with --ready to offer a restart.
// --recolor offers it for a new palette that a running Discord could not take.
// --menu shows the menu of the mod, which a click on the icon in the tray or Ctrl+Alt+P opens.
// --unthemed only tells the user that the theme could not be applied.
#include "icon.h"
#include "menu.h"
#include "notices.h"
#include "offer.h"
#include "overlay.h"
#include "page.h"
#include "recolor.h"
#include "settings.h"
#include "transition.h"
#include <memory>
#include <shellapi.h>
#include <string>
#include <timeapi.h>
#include <tlhelp32.h>
#include <vector>

namespace {
const double splashTimeout = 25, searchTimeout = 60, updateInterval = 30 * 60;
const DWORD updateReady = 10, updateBusy = 11;
const UINT trayMessage = WM_APP + 1;
HINSTANCE instance;
bool menuClicked = false;
int menuKey = 0;
std::wstring builds, root, options;
bool splash = true, transitions = true, cards = true, animated = true, skipped = false, quitting = false, menuWanted = false, settingsChanged = false;

bool belongsToDiscord(HANDLE process) {
    wchar_t path[2048];
    DWORD length = 2048;
    return QueryFullProcessImageNameW(process, 0, path, &length) && length > builds.size() &&
           CompareStringOrdinal(path, (int)builds.size(), builds.c_str(), (int)builds.size(), TRUE) == CSTR_EQUAL;
}

bool isDiscord(HWND window) {
    RECT area;
    if (!IsWindowVisible(window) || !GetWindowRect(window, &area) || area.right - area.left < 200 || area.bottom - area.top < 200) {
        return false;
    }
    DWORD id;
    GetWindowThreadProcessId(window, &id);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!process) {
        return false;
    }
    bool result = belongsToDiscord(process);
    CloseHandle(process);
    return result;
}

HWND findDiscord() {
    HWND found = nullptr;
    EnumWindows(
        [](HWND window, LPARAM found) -> BOOL {
            if (isDiscord(window)) {
                *(HWND *)found = window;
            }
            return !*(HWND *)found;
        },
        (LPARAM)&found);
    return found;
}

LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wide, LPARAM low) {
    switch (message) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_CLOSE:
        quitting = true;
        return 0;
    case WM_LBUTTONDOWN:
        skipped = true;
        return 0;
    case trayMessage:
        menuWanted |= low == WM_LBUTTONUP || low == WM_RBUTTONUP;
        return 0;
    case WM_HOTKEY:
        menuWanted = true;
        return 0;
    case settings::changed:
        settingsChanged = true;
        return 0;
    }
    return DefWindowProcW(window, message, wide, low);
}

void dispatchMessages() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        DispatchMessageW(&message);
    }
}

double now() {
    static LARGE_INTEGER frequency;
    LARGE_INTEGER counter;
    if (!frequency.QuadPart) {
        QueryPerformanceFrequency(&frequency);
    }
    QueryPerformanceCounter(&counter);
    return (double)counter.QuadPart / frequency.QuadPart;
}

void waitForNextFrame(double frameStart) {
    double rest = 1. / 60 - (now() - frameStart);
    Sleep(rest > .001 ? (DWORD)(rest * 1000) : 1);
}

void playSplash() {
    HDC screen = GetDC(nullptr);
    float scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.f;
    ReleaseDC(nullptr, screen);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    scale = std::min(scale, (work.right - work.left) * .8f / scene::width);
    SIZE size = {(LONG)(scene::width * scale), (LONG)(scene::height * scale)};
    Overlay overlay(instance, {(work.left + work.right - size.cx) / 2, (work.top + work.bottom - size.cy) / 2}, size);
    if (!overlay.ready()) {
        return;
    }

    double start = now(), checked = 0, closed = 0;
    while (true) {
        dispatchMessages();
        double time = now() - start;
        bool closing = skipped || quitting;
        if (!closing && !closed && time > scene::introLength && time - checked > .1) {
            checked = time;
            closing = time > splashTimeout || findDiscord();
        }
        if (closing && !closed) {
            closed = time;
        }
        double outro = closed ? (time - closed) / scene::outroLength : 0;
        if (outro >= 1) {
            break;
        }
        overlay.present([&](Gdiplus::Graphics &graphics) {
            graphics.ScaleTransform(scale, scale);
            scene::draw(graphics, time, outro);
        });
        waitForNextFrame(start + time);
    }
}

bool isDown(int key) { return GetAsyncKeyState(key) & 0x8000; }

/** Plays a transition when a click or key in Discord's window opens another page. */
class Watcher {
  public:
    /** Looks at the window in front. Returns how many milliseconds the next look can wait. */
    int look(HWND window) {
        RECT client;
        POINT corner = {0, 0};
        if (!GetClientRect(window, &client) || !ClientToScreen(window, &corner) || client.right < 200 || client.bottom < 200) {
            forget();
            return 250;
        }
        if (window != discord || client.right != width || client.bottom != height || corner.x != origin.x || corner.y != origin.y) {
            forget();
            discord = window;
            width = client.right;
            height = client.bottom;
            origin = corner;
            scale = GetDpiForWindow(window) / 96.f;
            header = headerArea(width, height, scale);
            remember();
            // Prepares the graphics card now, because that takes too long after a click.
            transition.load(page.pixels, width, height);
        }

        // A tap on a touchpad can end between two looks. Windows still reports it once.
        SHORT button = GetAsyncKeyState(VK_LBUTTON);
        bool tapped = button & 1;
        bool mouse = button & 0x8000 || isDown(VK_XBUTTON1) || isDown(VK_XBUTTON2);
        bool keys = isDown(VK_CONTROL) || isDown(VK_MENU) || isDown(VK_RETURN);
        double time = now();
        if ((mouse && !mouseWasDown) || (keys && !keysWereDown) || (tapped && !mouse && !mouseWasDown)) {
            press(time, mouse);
        }
        if (mouse || keys) {
            waiting = time + waitLength;
        }
        if (mouse) {
            released = time;
        }
        mouseWasDown = mouse;
        keysWereDown = keys;

        if (time < waiting) {
            if (holding && (time - pressed > .3 || time - released > .12 || hasMoved())) {
                release();
            }
            if (headerChange() == Change::page) {
                play();
            }
            return 8;
        }
        release();
        if (time - checked > 1) {
            checked = time;
            if (headerChange() != Change::none) {
                remember();
            }
        }
        return 15;
    }

    void forget() {
        release();
        discord = nullptr;
        waiting = 0;
    }

  private:
    // How long after a click another page can still appear.
    static constexpr double waitLength = .6;
    Transition transition{instance, windowClass};
    Picture page, fresh, strip;
    HWND discord = nullptr;
    int width = 0, height = 0;
    POINT origin = {}, cursor = {};
    RECT header = {};
    float scale = 1;
    double pressed = 0, released = 0, waiting = 0, checked = 0;
    bool mouseWasDown = false, keysWereDown = false, holding = false;

    void remember() {
        page.capture(origin, width, height);
        checked = now();
    }

    Change headerChange() {
        POINT corner = {origin.x + header.left, origin.y};
        if (!page.pixels || !strip.capture(corner, header.right - header.left, header.bottom)) {
            return Change::none;
        }
        return compareHeader(page, strip, {header.left, 0}, header, scale);
    }

    bool hasMoved() const {
        POINT place;
        GetCursorPos(&place);
        return abs(place.x - cursor.x) > 6 * scale || abs(place.y - cursor.y) > 6 * scale;
    }

    void press(double time, bool mouse) {
        release();
        waiting = time + waitLength;
        pressed = released = time;
        GetCursorPos(&cursor);
        if (!page.pixels || !fresh.capture(origin, width, height)) {
            return;
        }
        if (compareHeader(page, fresh, {0, 0}, header, scale) == Change::page) {
            // The page has already changed.
            play();
            return;
        }
        page.swap(fresh);
        // Keeps the old page on the screen while Discord switches, so the new one does not flash before the bands.
        // Only clicks on the server list, the channel list and the tabs do that.
        float x = (cursor.x - origin.x) / scale, y = (cursor.y - origin.y) / scale;
        bool navigation = x >= 0 && y >= 0 && cursor.x < origin.x + width && cursor.y < origin.y + height - 70 * scale &&
                          (x < 380 || (y < 40 && cursor.x < origin.x + width - 180 * scale));
        if (mouse && navigation && transition.isUnseen() && transition.load(page.pixels, width, height)) {
            holding = transition.present(origin, scale, 0, 0);
        }
    }

    void release() {
        if (holding) {
            transition.hide();
        }
        holding = false;
    }

    void play() {
        if (holding || transition.load(page.pixels, width, height)) {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
            transition.choose({cursor.x - origin.x, cursor.y - origin.y});
            double start = now(), time = 0;
            while (!quitting && time < Transition::length && GetForegroundWindow() == discord) {
                double progress = time / Transition::length;
                if (!transition.present(origin, scale, progress * progress * (3 - 2 * progress), time)) {
                    break;
                }
                dispatchMessages();
                // Presenting does not wait while the screen is off.
                if (now() - start - time < .001) {
                    Sleep(1);
                }
                time = now() - start;
            }
            transition.hide();
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
        }
        holding = false;
        waiting = 0;
        if (!transition.isUnseen()) {
            // Windows needs a moment to take the hidden window off the screen.
            Sleep(50);
        }
        remember();
    }
};

/** Starts a program without a console window. Returns its process, or null. */
HANDLE run(std::wstring command) {
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process;
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, root.c_str(), &startup, &process)) {
        return nullptr;
    }
    CloseHandle(process.hThread);
    return process.hProcess;
}

/** Runs the launcher without a window for one of its small tasks. */
HANDLE runTask(const wchar_t *task) {
    return run(L"\"" + root + L"runtime\\node.exe\" \"" + root + L"mod\\scripts\\launch.ts\" --directory \"" + root.substr(0, root.size() - 1) + L"\" " + task + options);
}

/** Puts the icon of the menu into the tray and offers its hotkey while Discord is in front. */
class MenuAccess {
  public:
    explicit MenuAccess(HWND window) : window(window) {}
    ~MenuAccess() {
        show(false);
        listen(false);
    }

    void show(bool wanted) {
        // Explorer forgets the icons when it restarts, so this repeats now and then.
        if (wanted == shown && (!wanted || now() - placed < 10)) {
            return;
        }
        NOTIFYICONDATAW data = {};
        data.cbSize = sizeof(data);
        data.hWnd = window;
        data.uID = 1;
        data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        data.uCallbackMessage = trayMessage;
        data.hIcon = (HICON)LoadImageW(instance, iconResource(IconKind::menu), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
        lstrcpynW(data.szTip, offer::russian() ? L"Меню P3R (Ctrl+Alt+P)" : L"P3R menu (Ctrl+Alt+P)", ARRAYSIZE(data.szTip));
        if (!wanted) {
            Shell_NotifyIconW(NIM_DELETE, &data);
        } else if (!Shell_NotifyIconW(NIM_MODIFY, &data)) {
            Shell_NotifyIconW(NIM_ADD, &data);
        }
        shown = wanted;
        placed = now();
    }

    void refresh() { placed = -10; }

    void listen(bool wanted) {
        if (wanted != listening) {
            listening = wanted;
            wanted ? RegisterHotKey(window, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'P') : UnregisterHotKey(window, 1);
        }
    }

  private:
    HWND window;
    bool shown = false, listening = false;
    double placed = 0;
};

void openMenu() {
    if (HWND open = FindWindowW(menuClass, nullptr)) {
        SetForegroundWindow(open);
        return;
    }
    wchar_t program[MAX_PATH];
    GetModuleFileNameW(nullptr, program, MAX_PATH);
    // A backslash before the quote would escape it.
    if (HANDLE process = run(L"\"" + std::wstring(program) + L"\" \"" + builds.substr(0, builds.size() - 1) + L"\" --menu" + options)) {
        AllowSetForegroundWindow(GetProcessId(process));
        CloseHandle(process);
    }
}

/** Gives the shortcuts the icon of the palette. */
void applyIcon() {
    std::wstring icon = writeIcon(instance, root);
    if (!icon.empty()) {
        updateShortcuts(root, icon);
    }
}

void watchDiscord(HWND control) {
    HANDLE process = nullptr;
    HWND known = nullptr;
    std::unique_ptr<Watcher> watcher;
    std::unique_ptr<Notices> notices;
    MenuAccess access(control);
    auto applySettings = [&] {
        offer::chooseLanguage(settings::text(root, L"language"));
        access.refresh();
        const Palette *before = palette;
        choosePalette(settings::paletteName(root, options));
        if (palette != before) {
            // Its shader holds the old colors.
            watcher.reset();
            if (HWND window = findDiscord()) {
                setWindowIcon(instance, window);
            }
            applyIcon();
        }
        bool watch = transitions && settings::isOn(root, L"transitions"), show = cards && settings::isOn(root, L"cards");
        if (watch != !!watcher) {
            watcher.reset(watch ? new Watcher : nullptr);
        }
        if (show != !!notices) {
            notices.reset(show ? new Notices(instance, animated) : nullptr);
        }
    };
    applySettings();
    double updated = now();
    double searching = now();
    while (!quitting) {
        if (!process) {
            if (HWND window = findDiscord()) {
                DWORD id;
                GetWindowThreadProcessId(window, &id);
                process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
                setWindowIcon(instance, window);
                wchar_t program[MAX_PATH];
                DWORD length = MAX_PATH;
                if (QueryFullProcessImageNameW(process, 0, program, &length)) {
                    refreshProgramIcon(program);
                }
            }
            if (!process && now() - searching > searchTimeout) {
                return;
            }
        } else if (WaitForSingleObject(process, 0) != WAIT_TIMEOUT) {
            // Discord may be restarting itself.
            CloseHandle(process);
            process = nullptr;
            searching = now();
        }

        if (process && now() - updated > updateInterval) {
            updated = now();
            CloseHandle(runTask(L"--background"));
        }
        if (settingsChanged) {
            settingsChanged = false;
            applySettings();
        }
        if (menuWanted) {
            menuWanted = false;
            openMenu();
        }

        HWND window = GetForegroundWindow();
        int rest = 250;
        bool front = process && window && (window == known || isDiscord(window));
        if (front && window != known) {
            // The first window only shows that Discord loads.
            setWindowIcon(instance, window);
        }
        known = front ? window : nullptr;
        access.show(process);
        access.listen(front);
        if (watcher && front) {
            rest = watcher->look(window);
        } else if (watcher) {
            watcher->forget();
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, rest, QS_ALLINPUT);
        dispatchMessages();
    }
    if (process) {
        CloseHandle(process);
    }
}

std::vector<HANDLE> discordProcesses() {
    std::vector<HANDLE> processes;
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(entry);
    for (BOOL found = Process32FirstW(all, &entry); found && processes.size() < MAXIMUM_WAIT_OBJECTS; found = Process32NextW(all, &entry)) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, entry.th32ProcessID);
        if (process && belongsToDiscord(process)) {
            processes.push_back(process);
        } else if (process) {
            CloseHandle(process);
        }
    }
    CloseHandle(all);
    return processes;
}

bool discordRuns() {
    std::vector<HANDLE> processes = discordProcesses();
    for (HANDLE process : processes) {
        CloseHandle(process);
    }
    return !processes.empty();
}

/** Changes the colors of a running Discord. Returns false if it needs a restart for that. */
bool recolorDiscord() {
    bool done = false;
    for (HANDLE process : discordProcesses()) {
        wchar_t program[MAX_PATH];
        DWORD length = MAX_PATH;
        std::string tables = QueryFullProcessImageNameW(process, 0, program, &length) ? recolor::readTables(program) : "";
        HANDLE opened = tables.empty() ? nullptr : OpenProcess(recolor::access, FALSE, GetProcessId(process));
        if (opened) {
            done |= recolor::apply(opened, tables, (int)(palette - palettes));
            CloseHandle(opened);
        }
        CloseHandle(process);
    }
    if (done) {
        // A new size makes Discord draw everything again.
        EnumWindows(
            [](HWND window, LPARAM) -> BOOL {
                RECT client;
                if (isDiscord(window) && !IsIconic(window) && GetClientRect(window, &client)) {
                    PostMessageW(window, WM_SIZE, IsZoomed(window) ? SIZE_MAXIMIZED : SIZE_RESTORED, MAKELPARAM(client.right, client.bottom));
                }
                return TRUE;
            },
            0);
    }
    return done;
}

/** Closing its window only hides Discord, so this ends it like Windows does when it shuts down. */
void endDiscord() {
    EnumWindows(
        [](HWND window, LPARAM) -> BOOL {
            DWORD id;
            GetWindowThreadProcessId(window, &id);
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
            if (process && belongsToDiscord(process)) {
                DWORD_PTR answer;
                SendMessageTimeoutW(window, WM_QUERYENDSESSION, 0, ENDSESSION_CLOSEAPP, SMTO_ABORTIFHUNG, 1000, &answer);
                SendMessageTimeoutW(window, WM_ENDSESSION, TRUE, ENDSESSION_CLOSEAPP, SMTO_ABORTIFHUNG, 1000, &answer);
            }
            CloseHandle(process);
            return TRUE;
        },
        0);
    std::vector<HANDLE> processes = discordProcesses();
    if (!processes.empty()) {
        WaitForMultipleObjects((DWORD)processes.size(), processes.data(), TRUE, 4000);
    }
    for (HANDLE process : processes) {
        TerminateProcess(process, 0);
        WaitForSingleObject(process, 2000);
        CloseHandle(process);
    }
}

/** Whether a full-screen game, a presentation or the lock screen is in front. */
bool isBusy() {
    QUERY_USER_NOTIFICATION_STATE state;
    return SUCCEEDED(SHQueryUserNotificationState(&state)) &&
           (state == QUNS_NOT_PRESENT || state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE);
}

/** Shows the card until the user answers or Discord ends. */
offer::Button askForRestart() {
    HDC screen = GetDC(nullptr);
    float scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.f;
    ReleaseDC(nullptr, screen);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    SIZE size = {(LONG)(offer::width * scale), (LONG)(offer::height * scale)};
    POINT place = {work.right - size.cx - (LONG)(12 * scale), work.bottom - size.cy - (LONG)(12 * scale)};
    Overlay overlay(instance, place, size, offerClass);
    double start = now(), checked = start;
    while (overlay.ready() && !quitting) {
        double time = now() - start, away = 1 - scene::easeOut(scene::clamp(time / .45));
        overlay.move({place.x + (LONG)(away * (size.cx + 12 * scale)), place.y});
        POINT cursor;
        GetCursorPos(&cursor);
        offer::Button hovered = offer::buttonAt((cursor.x - place.x) / scale, (cursor.y - place.y) / scale);
        overlay.present([&](Gdiplus::Graphics &graphics) {
            graphics.ScaleTransform(scale, scale);
            offer::draw(graphics, hovered, time);
        });
        dispatchMessages();
        if (skipped && hovered != offer::Button::none) {
            return hovered;
        }
        skipped = false;
        if (now() - checked > 2) {
            checked = now();
            if (!discordRuns()) {
                break;
            }
        }
        Sleep(16);
    }
    return offer::Button::later;
}

/** The update or the palette is already there, so a restart is all it needs. */
void offerRestart() {
    CreateMutexW(nullptr, FALSE, L"DiscordP3ROffer");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        return;
    }
    while (isBusy()) {
        if (!discordRuns()) {
            return;
        }
        Sleep(3000);
    }
    if (discordRuns() && askForRestart() == offer::Button::restart) {
        endDiscord();
        CloseHandle(run(L"\"" + root + L"Discord P3R.exe\"" + options));
    }
}

LRESULT CALLBACK handleMenu(HWND window, UINT message, WPARAM wide, LPARAM low) {
    switch (message) {
    case WM_CLOSE:
        quitting = true;
        return 0;
    case WM_KEYDOWN:
        menuKey = (int)wide;
        return 0;
    case WM_LBUTTONUP:
        menuClicked = true;
        return 0;
    case WM_NCHITTEST: {
        RECT area;
        GetWindowRect(window, &area);
        float scale = (area.right - area.left) / menu::width;
        return menu::isHandle(((short)LOWORD(low) - area.left) / scale, ((short)HIWORD(low) - area.top) / scale) ? HTCAPTION : HTCLIENT;
    }
    }
    return DefWindowProcW(window, message, wide, low);
}

int showMenu() {
    using namespace menu;
    CreateMutexW(nullptr, FALSE, menuClass);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (GetLastError() == ERROR_ALREADY_EXISTS || Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        return 1;
    }
    WNDCLASSW type = {};
    type.lpfnWndProc = handleMenu;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, (PCWSTR)IDC_ARROW);
    type.hIcon = LoadIconW(instance, iconResource(IconKind::menu));
    type.lpszClassName = menuClass;
    RegisterClassW(&type);

    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    float scale = std::min({GetDpiForSystem() / 96.f, (work.right - work.left) * .95f / menu::width, (work.bottom - work.top) * .95f / menu::height});
    SIZE size = {(LONG)(menu::width * scale), (LONG)(menu::height * scale)};
    Overlay overlay(instance, {(work.left + work.right - size.cx) / 2, (work.top + work.bottom - size.cy) / 2}, size, menuClass, false);
    if (!overlay.ready()) {
        return 1;
    }
    TextWriter writer;
    View view;
    auto refresh = [&] {
        std::wstring state = settings::readText(root + L"state.json"), other = settings::jsonValue(state, L"\"previous\"", L"version");
        view.versions = L"P3R " + settings::jsonValue(settings::readText(root + L"mod\\release.json"), L"", L"version") + L"   Discord " +
                        settings::jsonValue(state, L"\"current\"", L"version");
        view.other = GetFileAttributesW((builds + settings::jsonValue(state, L"\"previous\"", L"directory")).c_str()) != INVALID_FILE_ATTRIBUTES ? other : L"";
        for (int index = 0; index < toggles; index++) {
            view.on[index] = settings::isOn(root, items[index].setting) && options.find(items[index].option) == std::wstring::npos;
        }
    };
    refresh();

    HANDLE task = nullptr;
    int job = none;
    const Palette *shown = palette;
    auto say = [&](const wchar_t *russian, const wchar_t *english) { view.status = offer::russian() ? russian : english; };
    auto clear = [&] {
        view.status.clear();
        if (palette != shown) {
            say(L"Перезапустите Discord, чтобы перекрасить и его.", L"Restart Discord to change its colors too.");
        }
    };
    auto restart = [&] {
        shown = palette;
        endDiscord();
        CloseHandle(run(L"\"" + root + L"Discord P3R.exe\"" + options));
        quitting = true;
    };
    auto tellPlayers = [] {
        for (HWND player = nullptr; (player = FindWindowExW(nullptr, player, windowClass, nullptr));) {
            PostMessageW(player, settings::changed, 0, 0);
        }
    };
    auto choose = [&](int item, int step) {
        clear();
        if (item < toggles) {
            if (options.find(items[item].option) != std::wstring::npos) {
                say(L"Это выключено параметром в ярлыке Discord P3R.", L"An option in the Discord P3R shortcut turns this off.");
                return;
            }
            if (!settings::set(root, items[item].setting, !view.on[item])) {
                say(L"Не удалось сохранить настройку.", L"The setting could not be saved.");
            }
            tellPlayers();
            refresh();
            return;
        }
        if (item == paletteRow) {
            if (options.find(L" --palette ") != std::wstring::npos) {
                say(L"Палитру задаёт параметр в ярлыке Discord P3R.", L"An option in the Discord P3R shortcut sets the palette.");
                return;
            }
            const Palette &next = palettes[(palette - palettes + step + paletteCount) % paletteCount];
            if (!WritePrivateProfileStringW(L"mod", L"palette", next.setting, (root + L"settings.ini").c_str())) {
                say(L"Не удалось сохранить настройку.", L"The setting could not be saved.");
                return;
            }
            palette = &next;
            if (recolorDiscord() || !discordRuns()) {
                shown = palette;
            }
            clear();
            tellPlayers();
            return;
        }
        if (item == languageRow) {
            const wchar_t *next = (offer::russian() + step) % 2 ? L"ru" : L"en";
            if (!WritePrivateProfileStringW(L"mod", L"language", next, (root + L"settings.ini").c_str())) {
                say(L"Не удалось сохранить настройку.", L"The setting could not be saved.");
                return;
            }
            offer::chooseLanguage(next);
            clear();
            tellPlayers();
            return;
        }
        if (task) {
            say(L"Подождите, предыдущее действие ещё выполняется.", L"Please wait for the previous action.");
            return;
        }
        if (item == switchBuild && view.other.empty()) {
            say(L"Другой сборки пока нет. Она появится после обновления.", L"There is no other build yet. An update leaves one.");
            return;
        }
        // Both close Discord, which also ends a call.
        if ((item == switchBuild || item == restartDiscord) && view.armed != item) {
            view.armed = item;
            say(L"Discord закроется, звонок прервётся. Нажмите ещё раз.", L"This closes Discord and ends a call. Press again.");
            return;
        }
        view.armed = none;
        if (item == restartDiscord) {
            restart();
            return;
        }
        task = runTask(item == checkUpdate ? L"--background" : item == download ? L"--background --download" : item == switchBuild ? L"--switch-build" : L"--report");
        job = item;
        if (item == checkUpdate) {
            say(L"Ищу и скачиваю обновления…", L"Looking for updates and downloading them…");
        } else if (item == download) {
            say(L"Скачиваю Discord. Меню можно закрыть.", L"Downloading Discord. You can close the menu.");
        } else {
            say(L"Секунду…", L"One moment…");
        }
    };

    double start = now(), marker = 0, last = start;
    bool stale = true, raised = false;
    POINT pointer;
    GetCursorPos(&pointer);
    while (!quitting) {
        dispatchMessages();
        DWORD code = 1;
        if (task && WaitForSingleObject(task, 0) != WAIT_TIMEOUT) {
            GetExitCodeProcess(task, &code);
            CloseHandle(task);
            task = nullptr;
            stale = true;
            bool update = job == checkUpdate || job == download;
            if (update && code == updateReady) {
                say(L"Обновление готово. Перезапустите Discord.", L"An update is ready. Restart Discord.");
            } else if (update && code == updateBusy) {
                say(L"Обновление уже скачивается.", L"An update is already downloading.");
            } else if (code != 0) {
                say(L"Не получилось. Причина записана в отчёте об ошибке.", L"That did not work. The bug report has the reason.");
            } else if (update) {
                say(L"Новых обновлений нет.", L"There are no new updates.");
            } else if (job == switchBuild) {
                restart();
                break;
            } else {
                say(L"Отчёт открыт. Он никуда не отправлен.", L"The report is open. It was not sent anywhere.");
                ShellExecuteW(nullptr, L"open", (root + L"report.txt").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
        }

        RECT area;
        POINT cursor;
        GetWindowRect(overlay.handle(), &area);
        GetCursorPos(&cursor);
        overlay.move({area.left, area.top});
        int pointed = itemAt((cursor.x - area.left) / scale, (cursor.y - area.top) / scale);
        int direct = menuClicked ? optionAt((cursor.x - area.left) / scale, (cursor.y - area.top) / scale) : -1, before = view.selected;
        // The arrow keys keep their choice until the mouse moves.
        if (pointed >= 0 && (cursor.x != pointer.x || cursor.y != pointer.y || menuClicked)) {
            view.selected = pointed;
        }
        pointer = cursor;
        bool chosen = menuClicked && pointed >= 0;
        quitting |= (menuClicked && pointed == closeButton) || menuKey == VK_ESCAPE;
        if (menuKey == VK_DOWN || menuKey == VK_UP) {
            view.selected = (view.selected + (menuKey == VK_DOWN ? 1 : count - 1)) % count;
        }
        chosen |= menuKey == VK_RETURN || menuKey == VK_SPACE;
        bool back = menuKey == VK_LEFT;
        chosen |= (view.selected == paletteRow || view.selected == languageRow) && (back || menuKey == VK_RIGHT);
        stale |= view.selected != before || chosen || view.closeHovered != (pointed == closeButton);
        view.closeHovered = pointed == closeButton;
        if (view.selected != before) {
            view.armed = none;
            if (!task) {
                clear();
            }
        }
        menuClicked = false;
        menuKey = 0;
        if (chosen) {
            choose(view.selected, direct >= 0 ? direct - activeOption(view, view.selected) : back ? -1 : 1);
        }

        double time = now(), passed = time - last;
        last = time;
        double target = rowTop(view.selected);
        marker = !animated || !marker || fabs(target - marker) < .5 ? target : marker + (target - marker) * std::min(1., passed * 22);
        view.marker = (float)marker;
        double age = animated ? time - start : introLength;
        bool moving = age < introLength + .1 || marker != target;
        if (stale || moving) {
            overlay.present(
                [&](Gdiplus::Graphics &graphics) {
                    graphics.ScaleTransform(scale, scale);
                    draw(graphics, view, age);
                },
                [&](HDC canvas, SIZE area) {
                    writer.draw(canvas, area, scale, [&](TextWriter &text) { write(text, view, age); });
                });
            stale = false;
        }
        if (!raised) {
            raised = true;
            SetForegroundWindow(overlay.handle());
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, moving ? 8 : 40, QS_ALLINPUT);
    }
    if (task) {
        CloseHandle(task);
    }
    if (palette != shown && discordRuns()) {
        wchar_t program[MAX_PATH];
        GetModuleFileNameW(nullptr, program, MAX_PATH);
        CloseHandle(run(L"\"" + std::wstring(program) + L"\" \"" + builds.substr(0, builds.size() - 1) + L"\" --recolor" + options));
    }
    return 0;
}

void explainMissingTheme() {
    MessageBoxW(nullptr,
                offer::russian() ? L"Discord изменил формат тем, поэтому эта версия запущена без темы мода. Тема вернётся с обновлением мода."
                                 : L"Discord changed its theme format, so this version runs without the theme of the mod. An update of the mod will bring it back.",
                L"Discord P3R", MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
}

/** Ends the players of earlier starts, which can belong to an older version. */
void endOtherPlayers() {
    for (int attempt = 0; attempt < 30; attempt++) {
        HWND window = FindWindowW(windowClass, nullptr);
        if (!window) {
            return;
        }
        PostMessageW(window, WM_CLOSE, 0, 0);
        Sleep(100);
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE handleOfInstance, HINSTANCE, PWSTR, int) {
    int count;
    PWSTR *arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments || count < 2) {
        return 2;
    }
    instance = handleOfInstance;
    builds = std::wstring(arguments[1]) + L"\\";
    root = builds.substr(0, builds.find_last_of(L"\\/", builds.size() - 2) + 1);
    bool replace = false, menu = false, ready = false;
    for (int index = 2; index < count; index++) {
        std::wstring argument = arguments[index];
        if (argument == L"--ready") {
            ready = true;
        } else if (argument == L"--recolor") {
            ready = offer::recolors = true;
        } else if (argument == L"--unthemed") {
            explainMissingTheme();
            return 0;
        } else if (argument == L"--menu") {
            menu = true;
        } else if (argument == L"--replace") {
            replace = true;
        } else {
            options += L" " + argument;
            splash &= argument != L"--no-splash";
            transitions &= argument != L"--no-transitions";
            cards &= argument != L"--windows-notifications";
        }
    }

    choosePalette(settings::paletteName(root, options));
    offer::chooseLanguage(settings::text(root, L"language"));

    // Respect "Animation effects" in Windows settings.
    BOOL animations = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
    splash = splash && animations && !replace && settings::isOn(root, L"splash");
    transitions = transitions && animations;
    animated = animations;

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (menu) {
        return showMenu();
    }
    WNDCLASSW type = {};
    type.lpfnWndProc = handle;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, (PCWSTR)IDC_ARROW);
    type.lpszClassName = windowClass;
    if (ready) {
        type.lpszClassName = offerClass;
    } else {
        endOtherPlayers();
    }
    RegisterClassW(&type);
    // Lets the launcher and the installer ask this program to end at any time.
    HWND control = CreateWindowExW(WS_EX_TOOLWINDOW, type.lpszClassName, L"Discord P3R", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        return 1;
    }

    if (ready) {
        if (offer::recolors || (settings::isOn(root, L"update-notice") && options.find(L"--no-update-notice") == std::wstring::npos)) {
            offerRestart();
        }
        return 0;
    }
    // Do not cover a Discord that is already open.
    if (splash && !findDiscord()) {
        // Without this Windows rounds every pause up to 16 ms, which halves the frame rate.
        timeBeginPeriod(1);
        playSplash();
        timeEndPeriod(1);
    }
    if (!quitting) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        applyIcon();
        watchDiscord(control);
    }
    return 0;
}
