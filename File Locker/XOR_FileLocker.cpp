#include <windows.h>
#include <commdlg.h>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <map>
#include <cctype>
#include <cstdint>

using namespace std;

// ---------- Control IDs ----------
#define ID_EDIT_FILEPATH   101
#define ID_EDIT_KEY        102
#define ID_BTN_BROWSE      103
#define ID_BTN_RESERVE     104
#define ID_BTN_LOCK        105
#define ID_BTN_UNLOCK      106
#define ID_STATIC_STATUS   107
#define ID_BTN_RESET       109

HWND hEditFilePath, hEditKey, hStatus, g_mainHwnd;

const string KEYSTORE_FILE = "keystore.dat"; // lives next to the .exe

// Fixed internal key used ONLY to obfuscate keystore.dat's contents so it
// isn't plain readable/editable text (e.g. in Notepad). This is obfuscation,
// not real encryption -- anyone with the source code or the compiled .exe
// could extract this constant. Real protection would need OS-level file
// permissions or a proper crypto library. It's still worth doing here because
// it stops the casual "open in Notepad and delete a line" bypass.
const string KEYSTORE_MASTER_KEY = "Xk9#mQ2$pL7vR4Wn!Zc8Tj5Bh1Ys";

// ================= Core file logic (same XOR approach as before) =================
vector<unsigned char> readFileBytes(const string& filename) {
    ifstream file(filename, ios::binary);
    if (!file) throw runtime_error("Could not open file: " + filename);
    vector<unsigned char> buffer(
        (istreambuf_iterator<char>(file)),
        istreambuf_iterator<char>()
    );
    return buffer;
}

void writeFileBytes(const string& filename, const vector<unsigned char>& data) {
    ofstream file(filename, ios::binary);
    if (!file) throw runtime_error("Could not open file: " + filename);
    file.write(reinterpret_cast<const char*>(data.data()), data.size());
}

vector<unsigned char> xorTransform(const vector<unsigned char>& data, const string& key) {
    if (key.empty()) throw invalid_argument("Key must not be empty.");
    vector<unsigned char> result(data.size());
    for (size_t i = 0; i < data.size(); i++) {
        unsigned char keyByte = static_cast<unsigned char>(key[i % key.size()]);
        result[i] = data[i] ^ keyByte;
    }
    return result;
}

// ================= Key format validation =================
// Rules: length >= 8, at least one uppercase letter, at least one digit,
// at least one symbol from { _ @ # % & }, and must NOT start with underscore.
bool isValidKeyFormat(const string& key, string& errorMsg) {
    const string allowedSymbols = "_@#%&";
    errorMsg = "The key should contain an uppercase letter, at least one numeric digit, "
               "also contain symbols like _,@,#,%,& and not start with underscore. "
               "(Minimum length: 8)";

    if (key.length() < 8) return false;
    if (key[0] == '_') return false;

    bool hasUpper = false, hasDigit = false, hasSymbol = false;
    for (char c : key) {
        if (isupper(static_cast<unsigned char>(c))) hasUpper = true;
        if (isdigit(static_cast<unsigned char>(c))) hasDigit = true;
        if (allowedSymbols.find(c) != string::npos) hasSymbol = true;
    }
    return hasUpper && hasDigit && hasSymbol;
}

// ================= Trim leading/trailing whitespace =================
// Guards against stray spaces sneaking in from GUI text fields.
string trim(const string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

// ================= Simple key hashing (avoid storing plain key on disk) =================
// Uses our OWN FNV-1a implementation instead of std::hash, because std::hash's
// exact algorithm is NOT guaranteed to stay identical across compiler/library
// versions. If you ever rebuild with a different toolchain, old keystore.dat
// entries hashed with std::hash could silently stop matching. FNV-1a here is
// fixed and explicit, so a saved hash will always match the same key.
string hashKey(const string& key) {
    uint64_t h = 1469598103934665603ULL; // FNV offset basis
    const uint64_t prime = 1099511628211ULL;
    for (unsigned char c : key) {
        h ^= c;
        h *= prime;
    }
    ostringstream oss;
    oss << hex << h;
    return oss.str();
}

// ================= Keystore: maps file path -> (hashed key, lock state) =================
// The file on disk is obfuscated with KEYSTORE_MASTER_KEY so it isn't plain
// readable/editable text.
struct KeyEntry {
    string hash;
    bool locked; // tracks whether the file is CURRENTLY locked, so Lock/Unlock
                 // aren't just "toggle" -- pressing Lock twice in a row should
                 // NOT undo itself, and same for Unlock.
};

map<string, KeyEntry> loadKeyStore() {
    map<string, KeyEntry> store;

    ifstream in(KEYSTORE_FILE, ios::binary);
    if (!in) return store; // no file yet -- nothing reserved so far

    vector<unsigned char> obfuscatedBytes(
        (istreambuf_iterator<char>(in)),
        istreambuf_iterator<char>()
    );
    if (obfuscatedBytes.empty()) return store;

    // De-obfuscate back to plain "path|hash|lockedFlag" lines
    string content(obfuscatedBytes.size(), '\0');
    for (size_t i = 0; i < obfuscatedBytes.size(); i++) {
        content[i] = obfuscatedBytes[i] ^ KEYSTORE_MASTER_KEY[i % KEYSTORE_MASTER_KEY.size()];
    }

    istringstream iss(content);
    string line;
    while (getline(iss, line)) {
        size_t sep1 = line.find('|');
        if (sep1 == string::npos) continue;
        size_t sep2 = line.find('|', sep1 + 1);
        if (sep2 == string::npos) continue;

        string path = line.substr(0, sep1);
        string hash = line.substr(sep1 + 1, sep2 - sep1 - 1);
        bool locked = (line.substr(sep2 + 1) == "1");

        store[path] = KeyEntry{hash, locked};
    }
    return store;
}

void saveKeyStore(const map<string, KeyEntry>& store) {
    ostringstream oss;
    for (map<string, KeyEntry>::const_iterator it = store.begin(); it != store.end(); ++it) {
        oss << it->first << "|" << it->second.hash << "|" << (it->second.locked ? "1" : "0") << "\n";
    }
    string content = oss.str();

    // Obfuscate before writing to disk
    vector<unsigned char> obfuscatedBytes(content.size());
    for (size_t i = 0; i < content.size(); i++) {
        obfuscatedBytes[i] = static_cast<unsigned char>(content[i]) ^
                              static_cast<unsigned char>(KEYSTORE_MASTER_KEY[i % KEYSTORE_MASTER_KEY.size()]);
    }

    ofstream out(KEYSTORE_FILE, ios::binary | ios::trunc);
    out.write(reinterpret_cast<const char*>(obfuscatedBytes.data()), obfuscatedBytes.size());
    out.close();

    // NOTE: we intentionally do NOT mark this file hidden anymore.
    // Writing a file and then immediately hiding it is a pattern that
    // antivirus behavior-monitoring (including Windows Defender) associates
    // with ransomware, and can cause the file to be quarantined/deleted
    // moments after being written -- which looked exactly like "reserved
    // successfully" followed by "no key found." The content is still
    // obfuscated, which was the actual security improvement; hiding it was
    // just cosmetic and not worth the risk.
}

// ================= GUI helpers =================
string getEditText(HWND hEdit) {
    int len = GetWindowTextLengthA(hEdit);
    string text(len, '\0');
    GetWindowTextA(hEdit, &text[0], len + 1);
    return text;
}

void setStatus(const string& msg) {
    SetWindowTextA(hStatus, msg.c_str());
}

void browseForFile(HWND hwnd) {
    char filename[MAX_PATH] = "";
    OPENFILENAMEA ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = filename;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = "All Files\0*.*\0Text Files\0*.txt\0";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;

    // The dialog itself lets the user navigate to Desktop, Downloads,
    // Documents, Pictures, or anywhere else on the system.
    if (GetOpenFileNameA(&ofn)) {
        SetWindowTextA(hEditFilePath, filename);
    }
}

// ================= Small popup prompt (used by Reset to ask for a key) =================
// This is a lightweight "modal" popup: it disables the main window, runs its
// own message loop until closed, then re-enables the main window. No .rc
// dialog resource file is needed, so it builds the same way as the rest of
// this project.
static HWND g_promptEdit = NULL;
static bool g_promptConfirmed = false;
static string g_promptValue;

LRESULT CALLBACK PromptWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == 1) { // OK
                char buf[256] = "";
                GetWindowTextA(g_promptEdit, buf, sizeof(buf));
                g_promptValue = buf;
                g_promptConfirmed = true;
                DestroyWindow(hwnd);
            } else if (id == 2) { // Cancel
                g_promptConfirmed = false;
                DestroyWindow(hwnd);
            }
            break;
        }
        case WM_CLOSE:
            g_promptConfirmed = false;
            DestroyWindow(hwnd);
            break;
        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

// Shows a small popup asking for one line of text (e.g. a key).
// Returns true if the user clicked OK (value placed in outValue),
// false if they clicked Cancel or closed the popup.
bool promptForInput(HWND hwndParent, const string& title, const string& labelText, string& outValue) {
    static bool classRegistered = false;
    const char* CLASS_NAME = "SimplePromptDialog";

    if (!classRegistered) {
        WNDCLASSA wc = {};
        wc.lpfnWndProc = PromptWindowProc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = CLASS_NAME;
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        RegisterClassA(&wc);
        classRegistered = true;
    }

    g_promptConfirmed = false;
    g_promptValue.clear();

    // CW_USEDEFAULT is only reliable for WS_OVERLAPPED windows -- for a
    // WS_POPUP window like this one, its behavior is undefined and can
    // collapse the position to (0,0), making the popup easy to miss
    // entirely (which looks exactly like "nothing was entered"). So we
    // explicitly center it over the parent window instead.
    const int dlgWidth = 320, dlgHeight = 150;
    RECT parentRect;
    GetWindowRect(hwndParent, &parentRect);
    int x = parentRect.left + ((parentRect.right - parentRect.left) - dlgWidth) / 2;
    int y = parentRect.top + ((parentRect.bottom - parentRect.top) - dlgHeight) / 2;

    HWND hDlg = CreateWindowExA(
        WS_EX_DLGMODALFRAME, CLASS_NAME, title.c_str(),
        WS_POPUP | WS_CAPTION | WS_SYSMENU,
        x, y, dlgWidth, dlgHeight,
        hwndParent, NULL, GetModuleHandle(NULL), NULL
    );

    CreateWindowA("STATIC", labelText.c_str(), WS_VISIBLE | WS_CHILD,
        20, 15, 270, 20, hDlg, NULL, NULL, NULL);

    g_promptEdit = CreateWindowA("EDIT", "", WS_VISIBLE | WS_CHILD | WS_BORDER,
        20, 40, 270, 22, hDlg, NULL, NULL, NULL);

    CreateWindowA("BUTTON", "OK", WS_VISIBLE | WS_CHILD,
        90, 80, 70, 26, hDlg, (HMENU)1, NULL, NULL);

    CreateWindowA("BUTTON", "Cancel", WS_VISIBLE | WS_CHILD,
        170, 80, 70, 26, hDlg, (HMENU)2, NULL, NULL);

    EnableWindow(hwndParent, FALSE);
    ShowWindow(hDlg, SW_SHOW);
    SetForegroundWindow(hDlg);
    SetFocus(g_promptEdit);

    MSG msg;
    while (IsWindow(hDlg) && GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    EnableWindow(hwndParent, TRUE);
    SetForegroundWindow(hwndParent);

    outValue = g_promptValue;
    return g_promptConfirmed;
}

// ---------- "Reserve Key" button: validates format, then stores the hash ----------
void reserveKey() {
    string filePath = trim(getEditText(hEditFilePath));
    string key = trim(getEditText(hEditKey));

    if (filePath.empty()) {
        setStatus("Error: please choose a file first.");
        return;
    }

    auto store = loadKeyStore();

    // Block reservation if a key already exists for this file.
    // This stops anyone from overwriting someone else's reserved key.
    if (store.find(filePath) != store.end()) {
        setStatus("Can't reserve key: a key is already reserved for this file.");
        return;
    }

    string errorMsg;
    if (!isValidKeyFormat(key, errorMsg)) {
        setStatus(errorMsg);
        return;
    }

    store[filePath] = KeyEntry{hashKey(key), false}; // starts unlocked
    saveKeyStore(store);

    setStatus("Key reserved successfully for this file.");
}

// ---------- "Reset" button: changes a file's key, but only if the CURRENT
// key is entered correctly first. This proves the requester actually knows
// the existing key before they're allowed to replace it. ----------
void resetKey() {
    string filePath = trim(getEditText(hEditFilePath));

    if (filePath.empty()) {
        setStatus("Error: please choose a file first.");
        return;
    }

    auto store = loadKeyStore();
    auto it = store.find(filePath);
    if (it == store.end()) {
        setStatus("No key has been reserved for this file yet. Please reserve a key first.");
        return;
    }

    // Step 1: prompt for the EXISTING key and verify it
    string oldKeyEntered;
    bool confirmed1 = promptForInput(g_mainHwnd, "Verify Current Key",
        "Enter the existing key for this file:", oldKeyEntered);
    if (!confirmed1) {
        setStatus("Reset cancelled.");
        return;
    }
    oldKeyEntered = trim(oldKeyEntered);

    if (it->second.hash != hashKey(oldKeyEntered)) {
        setStatus("Please enter a correct key.");
        return;
    }

    // Step 2: only now, prompt for the new key
    string newKeyEntered;
    bool confirmed2 = promptForInput(g_mainHwnd, "Set New Key",
        "Enter a new key for this file:", newKeyEntered);
    if (!confirmed2) {
        setStatus("Reset cancelled.");
        return;
    }
    newKeyEntered = trim(newKeyEntered);

    string errorMsg;
    if (!isValidKeyFormat(newKeyEntered, errorMsg)) {
        setStatus(errorMsg);
        return;
    }

    bool wasLocked = it->second.locked; // preserve current lock state
    store[filePath] = KeyEntry{hashKey(newKeyEntered), wasLocked};
    saveKeyStore(store);

    setStatus("Key reset successfully for this file. Use the new key from now on.");
}

// ---------- Lock/Unlock: checks the entered key against the reserved key first ----------
void runXorOperation(bool isLocking) {
    string filePath = trim(getEditText(hEditFilePath));
    string key = trim(getEditText(hEditKey));

    if (filePath.empty()) {
        setStatus("Error: please choose a file first.");
        return;
    }
    if (key.empty()) {
        setStatus("Error: please enter a key.");
        return;
    }

    auto store = loadKeyStore();
    auto it = store.find(filePath);
    if (it == store.end()) {
        setStatus("No key has been reserved for this file yet. Please reserve a key first.");
        return;
    }

    if (it->second.hash != hashKey(key)) {
        setStatus("Please enter a correct key.");
        return;
    }

    // Block redundant operations: Lock only works if currently unlocked,
    // Unlock only works if currently locked. Without this, pressing Lock
    // twice in a row would silently undo itself (since XOR applied twice
    // restores the original bytes) -- which was the bug being fixed here.
    if (isLocking && it->second.locked) {
        setStatus("This file is already locked.");
        return;
    }
    if (!isLocking && !it->second.locked) {
        setStatus("This file is already unlocked.");
        return;
    }

    try {
        vector<unsigned char> data = readFileBytes(filePath);
        vector<unsigned char> transformed = xorTransform(data, key);
        writeFileBytes(filePath, transformed); // overwrite same file, in place

        // Flip and persist the lock state now that the operation succeeded
        it->second.locked = isLocking;
        saveKeyStore(store);

        setStatus(isLocking
            ? "File locked successfully."
            : "File unlocked successfully.");
    } catch (const exception& e) {
        setStatus(string("Error: ") + e.what());
    }
}

// ================= Window procedure =================
LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            CreateWindowA("STATIC", "File:", WS_VISIBLE | WS_CHILD,
                20, 20, 60, 20, hwnd, NULL, NULL, NULL);

            hEditFilePath = CreateWindowA("EDIT", "", WS_VISIBLE | WS_CHILD | WS_BORDER,
                90, 20, 260, 22, hwnd, (HMENU)ID_EDIT_FILEPATH, NULL, NULL);

            CreateWindowA("BUTTON", "Browse...", WS_VISIBLE | WS_CHILD,
                360, 20, 90, 22, hwnd, (HMENU)ID_BTN_BROWSE, NULL, NULL);

            CreateWindowA("STATIC", "Key:", WS_VISIBLE | WS_CHILD,
                20, 60, 60, 20, hwnd, NULL, NULL, NULL);

            hEditKey = CreateWindowA("EDIT", "", WS_VISIBLE | WS_CHILD | WS_BORDER,
                90, 60, 260, 22, hwnd, (HMENU)ID_EDIT_KEY, NULL, NULL);

            // Reserve Key and Reset Key share their own row below the file/key fields
            CreateWindowA("BUTTON", "Reserve Key", WS_VISIBLE | WS_CHILD,
                90, 95, 110, 28, hwnd, (HMENU)ID_BTN_RESERVE, NULL, NULL);

            CreateWindowA("BUTTON", "Reset Key", WS_VISIBLE | WS_CHILD,
                210, 95, 110, 28, hwnd, (HMENU)ID_BTN_RESET, NULL, NULL);

            CreateWindowA("BUTTON", "Lock File", WS_VISIBLE | WS_CHILD,
                90, 135, 110, 30, hwnd, (HMENU)ID_BTN_LOCK, NULL, NULL);

            CreateWindowA("BUTTON", "Unlock File", WS_VISIBLE | WS_CHILD,
                240, 135, 110, 30, hwnd, (HMENU)ID_BTN_UNLOCK, NULL, NULL);

            hStatus = CreateWindowA("STATIC", "Ready.", WS_VISIBLE | WS_CHILD,
                20, 185, 430, 60, hwnd, (HMENU)ID_STATIC_STATUS, NULL, NULL);

            break;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == ID_BTN_BROWSE) {
                browseForFile(hwnd);
            } else if (id == ID_BTN_RESERVE) {
                reserveKey();
            } else if (id == ID_BTN_RESET) {
                resetKey();
            } else if (id == ID_BTN_LOCK) {
                runXorOperation(true);
            } else if (id == ID_BTN_UNLOCK) {
                runXorOperation(false);
            }
            break;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

// ================= Entry point =================
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    const char CLASS_NAME[] = "XorLockerWindowClassV2";

    WNDCLASSA wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(
        0, CLASS_NAME, "XOR File Locker",
        WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 480, 300,
        NULL, NULL, hInstance, NULL
    );

    if (!hwnd) return 0;

    g_mainHwnd = hwnd;

    ShowWindow(hwnd, nCmdShow);

    MSG msg = {};
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}
