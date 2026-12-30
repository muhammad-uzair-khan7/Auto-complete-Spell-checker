#define NOMINMAX
#include <windows.h>
#include <gdiplus.h>
#include <filesystem>
#include "dictionary.h"

using namespace std;
using namespace Gdiplus;
namespace fs = std::filesystem;

unique_ptr<Dictionary> dictionary;
HWND wordInput, checkButton, clearButton, addButton, deleteButton, prefixList, spellingList;
HWND inputStatus, prefixStatus, spellingStatus;
HFONT normalFont, inputFont, resultFont;
HBRUSH whiteBrush, backgroundBrush;
string currentWord;                 // the word being typed (last word of the sentence)
vector<string> completions;         // autocomplete results
bool spellingChecked = false, exactMatch = false;
constexpr int ID_INPUT = 101, ID_CHECK = 102, ID_CLEAR = 103, ID_PREFIX = 104, ID_SPELLING = 105, ID_ADD = 106, ID_DELETE = 107;
const Color ink(25,43,62), muted(100,116,132), teal(10,119,111);

// ---------- small helpers ----------
wstring wide(const string& s) { return wstring(s.begin(), s.end()); }
void setText(HWND control, const string& s) { SetWindowTextW(control, wide(s).c_str()); }

string readInput() {
    wchar_t buffer[512]{};
    GetWindowTextW(wordInput, buffer, 512);
    string text;
    for (wchar_t c : wstring(buffer)) text.push_back(c < 128 ? char(c) : '?');
    return text;
}

// Splits a sentence into words. Anything that isn't a letter is a separator.
vector<string> splitWords(const string& text) {
    vector<string> words;
    string cur;
    for (char c : text) {
        if (isalpha((unsigned char)c)) cur.push_back(c);
        else if (!cur.empty()) { words.push_back(cur); cur.clear(); }
    }
    if (!cur.empty()) words.push_back(cur);
    return words;
}

void writeList(HWND list, const vector<string>& rows) {
    SendMessage(list, WM_SETREDRAW, FALSE, 0);
    SendMessage(list, LB_RESETCONTENT, 0, 0);
    for (const auto& row : rows) SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)wide(row).c_str());
    SendMessage(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
}

// ---------- runs on every keystroke ----------
void inputChanged(HWND window) {
    completions.clear(); currentWord.clear();
    spellingChecked = false; exactMatch = false;
    writeList(spellingList, {});
    setText(spellingStatus, "Press Check spelling or Enter.");

    string text = readInput();
    auto words = splitWords(text);
    bool typingWord = !text.empty() && isalpha((unsigned char)text.back());

    if (words.empty()) {
        setText(inputStatus, "Type a word or a sentence.");
        setText(prefixStatus, "Enter a word or prefix.");
    } else if (typingWord) {
        currentWord = normalize(words.back());              // only the last word
        completions = dictionary->autocomplete(currentWord);
        setText(inputStatus, "Completing: " + currentWord);
        setText(prefixStatus, completions.empty() ? "No suggestions found."
            : to_string(completions.size()) + " matches - alphabetical order");
    } else {
        setText(inputStatus, to_string(words.size()) + " word(s) in sentence");
        setText(prefixStatus, "Type a word to see suggestions.");
    }
    writeList(prefixList, completions);
    InvalidateRect(window, nullptr, FALSE);
}

// ---------- checks every word in the sentence ----------
void checkSpelling(HWND window) {
    auto words = splitWords(readInput());
    if (words.empty()) { SetFocus(wordInput); return; }

    vector<string> rows;
    int wrong = 0;
    for (const auto& raw : words) {
        string w = normalize(raw);
        SpellResult r = dictionary->check(w);
        if (r.found) continue;                              // correct word, skip
        ++wrong;
        string line = w + "  ->  ";
        if (r.suggestions.empty()) line += "no suggestions";
        for (size_t i = 0; i < r.suggestions.size(); ++i) {
            if (i) line += ", ";
            line += r.suggestions[i].word;
        }
        rows.push_back(line);
    }
    spellingChecked = true; exactMatch = (wrong == 0);
    setText(spellingStatus, wrong == 0 ? "All words are correct"
        : to_string(wrong) + " word(s) not found");
    writeList(spellingList, rows);
    InvalidateRect(window, nullptr, FALSE);
}

// ---------- Add and Delete buttons: use the word being typed ----------
void changeWord(HWND window, bool add) {
    string word = currentWord;
    if (word.empty()) { setText(inputStatus, "Type a word first."); return; }
    bool done = add ? dictionary->addWord(word) : dictionary->removeWord(word);
    inputChanged(window);                                             // refresh the suggestions
    if (add) setText(inputStatus, word + (done ? " was added." : " is already in the dictionary."));
    else setText(inputStatus, word + (done ? " was deleted." : " is not in the dictionary."));
}

// ---------- picking an autocomplete suggestion replaces only the last word ----------
void useSuggestion(HWND list) {
    if (list != prefixList) return;
    int index = (int)SendMessage(list, LB_GETCURSEL, 0, 0);
    if (index < 0 || index >= (int)completions.size()) return;

    string text = readInput();
    size_t cut = text.size();
    while (cut > 0 && isalpha((unsigned char)text[cut - 1])) --cut;   // find start of last word
    string newText = text.substr(0, cut) + completions[index];

    SetWindowTextW(wordInput, wide(newText).c_str());   // EN_CHANGE refreshes the panels
    SetFocus(wordInput);
    SendMessage(wordInput, EM_SETSEL, -1, -1);          // cursor to the end
}

// ---------- drawing ----------
void label(Graphics& g, const wstring& text, float x, float y, float size, Color color, bool bold = false, float width = 900, float height = 35) {
    FontFamily family(L"Segoe UI");
    Font font(&family, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush brush(color);
    RectF box(x, y, width, height);
    g.DrawString(text.c_str(), -1, &font, box, nullptr, &brush);
}
void rectangle(Graphics& g, float x, float y, float width, float height, Color color) {
    SolidBrush brush(color); g.FillRectangle(&brush, x, y, width, height);
}
void paint(HWND window, HDC dc) {
    RECT r; GetClientRect(window, &r);
    if (r.right <= 0 || r.bottom <= 0) return;
    Bitmap buffer(r.right, r.bottom, PixelFormat32bppARGB);   // draw off-screen first (no flicker)
    Graphics g(&buffer);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(Color(244,247,251));
    const float w = (float)r.right, h = (float)r.bottom, half = (w - 72) / 2;
    rectangle(g, 0, 0, w, 106, Color(21,42,60));
    label(g, L"WORDWISE  /  DSA PROJECT", 30, 17, 11, Color(122,217,204), true);
    label(g, L"Autocomplete & Spell Checker", 28, 40, 29, Color(245,249,252), true);
    label(g, L"C++   |   FULLY OFFLINE", w - 210, 22, 11, Color(185,207,218), true, 190);

    rectangle(g, 28, 128, w - 56, 143, Color(255,255,255));
    label(g, L"TYPE A WORD OR A SENTENCE", 46, 145, 11, teal, true);
    label(g, L"01  AUTOCOMPLETE", 44, 303, 13, teal, true, half - 24);
    label(g, L"02  SPELL CHECK", 60 + half, 303, 13, teal, true, half - 24);
    rectangle(g, 28, 329, half, h - 485, Color(255,255,255));
    rectangle(g, 44 + half, 329, half, h - 485, Color(255,255,255));
    label(g, L"Trie + alphabetical depth-first search", 44, 369, 11, muted, false, half - 28);
    label(g, L"Double-click a suggestion, or select it and press Enter.", 44, h - 186, 10, muted, false, half - 24);
    label(g, L"At most 5 corrections per word. Maximum edit distance: 2.", 60 + half, h - 186, 10, muted, false, half - 24);

    rectangle(g, 28, h - 137, w - 56, 80, Color(229,240,240));
    label(g, L"PATH IN THE TRIE", 44, h - 123, 10, teal, true);
    wstring path = L"root";
    for (char c : currentWord.substr(0, 11)) path += L"  >  " + wstring(1, c);
    label(g, path, 44, h - 98, 13, ink, true, w - 155);
    const auto stats = to_wstring(dictionary->size()) + L" words  /  " + to_wstring(dictionary->nodeCount()) + L" trie nodes  /  lowercase English";
    label(g, stats, 30, h - 24, 10, muted, false, w - 60);
    Graphics screen(dc); screen.DrawImage(&buffer, 0, 0);
}

// ---------- positions of all controls ----------
void layout(HWND window) {
    RECT r; GetClientRect(window, &r);
    const int clientWidth = r.right, clientHeight = r.bottom;
    const int half = (clientWidth - 72) / 2;
    MoveWindow(wordInput, 46, 180, clientWidth - 502, 39, TRUE);
    MoveWindow(checkButton, clientWidth - 442, 180, 130, 40, TRUE);
    MoveWindow(addButton, clientWidth - 302, 180, 80, 40, TRUE);
    MoveWindow(deleteButton, clientWidth - 212, 180, 80, 40, TRUE);
    MoveWindow(clearButton, clientWidth - 120, 180, 74, 40, TRUE);
    MoveWindow(inputStatus, 46, 234, clientWidth - 92, 23, TRUE);
    MoveWindow(prefixStatus, 44, 344, half - 32, 23, TRUE);
    MoveWindow(spellingStatus, 60 + half, 344, half - 32, 23, TRUE);
    MoveWindow(prefixList, 44, 413, half - 32, clientHeight - 610, TRUE);
    MoveWindow(spellingList, 60 + half, 413, half - 32, clientHeight - 610, TRUE);
}
HWND control(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int id, HFONT font) {
    HWND child = CreateWindowW(cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessage(child, WM_SETFONT, (WPARAM)font, TRUE);
    return child;
}

// ---------- handles every Windows event ----------
LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_CREATE:
        normalFont = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        inputFont = CreateFontW(-23, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        resultFont = CreateFontW(-17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        whiteBrush = CreateSolidBrush(RGB(255,255,255)); backgroundBrush = CreateSolidBrush(RGB(244,247,251));
        wordInput = control(window, L"EDIT", L"", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, ID_INPUT, inputFont);
        SendMessage(wordInput, EM_SETLIMITTEXT, 256, 0);
        SendMessage(wordInput, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(10,10));
        checkButton = control(window, L"BUTTON", L"Check spelling", WS_TABSTOP | BS_OWNERDRAW, ID_CHECK, normalFont);
        addButton = control(window, L"BUTTON", L"Add", WS_TABSTOP | BS_OWNERDRAW, ID_ADD, normalFont);
        deleteButton = control(window, L"BUTTON", L"Delete", WS_TABSTOP | BS_OWNERDRAW, ID_DELETE, normalFont);
        clearButton = control(window, L"BUTTON", L"Clear", WS_TABSTOP | BS_OWNERDRAW, ID_CLEAR, normalFont);
        prefixList = control(window, L"LISTBOX", L"Autocomplete suggestions", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, ID_PREFIX, resultFont);
        spellingList = control(window, L"LISTBOX", L"Spelling suggestions", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, ID_SPELLING, resultFont);
        SendMessage(prefixList, LB_SETITEMHEIGHT, 0, 29); SendMessage(spellingList, LB_SETITEMHEIGHT, 0, 29);
        inputStatus = control(window, L"STATIC", L"", SS_LEFT, 201, normalFont);
        prefixStatus = control(window, L"STATIC", L"", SS_LEFT, 202, normalFont);
        spellingStatus = control(window, L"STATIC", L"", SS_LEFT, 203, normalFont);
        inputChanged(window); return 0;
    case WM_SIZE: layout(window); InvalidateRect(window, nullptr, FALSE); return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO*)lp)->ptMinTrackSize = {960,800}; return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_INPUT && HIWORD(wp) == EN_CHANGE) inputChanged(window);
        if (LOWORD(wp) == ID_CHECK) checkSpelling(window);
        if (LOWORD(wp) == ID_ADD || LOWORD(wp) == ID_DELETE) changeWord(window, LOWORD(wp) == ID_ADD);
        if (LOWORD(wp) == ID_CLEAR) { SetWindowTextW(wordInput, L""); SetFocus(wordInput); }
        if ((LOWORD(wp) == ID_PREFIX || LOWORD(wp) == ID_SPELLING) && HIWORD(wp) == LBN_DBLCLK) useSuggestion((HWND)lp);
        return 0;
    case WM_DRAWITEM: {
        auto item = (DRAWITEMSTRUCT*)lp;
        bool primary = item->CtlID == ID_CHECK;
        HBRUSH brush = CreateSolidBrush(primary ? RGB(10,119,111) : RGB(230,238,240));
        FillRect(item->hDC, &item->rcItem, brush); DeleteObject(brush);
        SetBkMode(item->hDC, TRANSPARENT); SetTextColor(item->hDC, primary ? RGB(255,255,255) : RGB(25,43,62));
        SelectObject(item->hDC, normalFont);
        RECT box = item->rcItem;
        wchar_t caption[32]; GetWindowTextW(item->hwndItem, caption, 32);
        DrawTextW(item->hDC, caption, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (item->itemState & ODS_FOCUS) { InflateRect(&box, -4, -4); DrawFocusRect(item->hDC, &box); }
        return TRUE;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, RGB(255,255,255));
        SetTextColor((HDC)wp, ((HWND)lp == spellingStatus && spellingChecked) ? (exactMatch ? RGB(10,119,111) : RGB(153,92,37)) : RGB(55,75,92));
        return (LRESULT)whiteBrush;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(window, &ps); paint(window, dc); EndPaint(window, &ps); return 0; }
    case WM_DESTROY:
        DeleteObject(normalFont); DeleteObject(inputFont); DeleteObject(resultFont);
        DeleteObject(whiteBrush); DeleteObject(backgroundBrush); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

// ---------- program starts here ----------
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
    SetProcessDPIAware();
    try {
        wchar_t path[32768]{}; GetModuleFileNameW(nullptr, path, 32768);
        fs::current_path(fs::path(path).parent_path());     // so data/dictionary.txt is found next to the exe
        dictionary = make_unique<Dictionary>(Dictionary::readFile("data/dictionary.txt"));
    } catch (const exception& error) {
        MessageBoxA(nullptr, error.what(), "Wordwise - Dictionary error", MB_OK | MB_ICONERROR); return 1;
    }
    GdiplusStartupInput startup; ULONG_PTR token;
    if (GdiplusStartup(&token, &startup, nullptr) != Ok) return 1;
    WNDCLASSW cls{}; cls.lpfnWndProc = windowProc; cls.hInstance = instance;
    cls.lpszClassName = L"WordwiseDSA"; cls.hCursor = LoadCursorW(nullptr, IDC_ARROW); cls.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassW(&cls);
    HWND window = CreateWindowW(cls.lpszClassName, L"Wordwise | Autocomplete & Spell Checker", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1060, 820, nullptr, nullptr, instance, nullptr);
    if (!window) { GdiplusShutdown(token); return 1; }
    ShowWindow(window, show); UpdateWindow(window); SetFocus(wordInput);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            HWND focused = GetFocus();
            if (focused == prefixList || focused == spellingList) useSuggestion(focused);
            else if (focused == wordInput || focused == checkButton) checkSpelling(window);
            else { TranslateMessage(&msg); DispatchMessageW(&msg); }
        } else if (!IsDialogMessageW(window, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    GdiplusShutdown(token); return 0;
}