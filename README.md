 🔒 XOR File Locker

A lightweight file encryption and access-control tool written in **C++**, built as a **native Win32 GUI application**. It lets a user lock (encrypt) and unlock (decrypt) any file in place using a password-protected key, built on the XOR cipher.
This project was built as a hands-on exploration of core security concepts — ciphers, key management, and access control — as part of a software engineering / cybersecurity learning path.

 ✨ Features

- **In-place file locking** — encrypts/decrypts the same file directly; no separate output file is created.
- **Password-protected keys** — a key must be *reserved* for a file before it can be locked or unlocked, and every action is checked against it.
- **Strong key format rules** — enforced at reservation time:
  - Minimum length of 8 characters
  - At least one uppercase letter
  - At least one numeric digit
  - At least one symbol from `_ @ # % &`
  - Cannot start with an underscore
- **Reserve-once protection** — a key can only be reserved for a file once; it can't be silently overwritten by someone else.
- **Safe key reset** — changing a file's key requires proving the *current* key first (via a verification prompt), before a new key is accepted.
- **Lock-state tracking** — Lock and Unlock are no longer just "toggle" actions; the app tracks whether a file is currently locked so repeating an action is blocked rather than silently undoing itself.
- **Hashed key storage** — keys are never stored in plain text. Each key is passed through a custom, version-stable **FNV-1a hash** before being saved.
- **Obfuscated keystore** — the local keystore file (`keystore.dat`) is XOR-obfuscated on disk so it isn't readable/editable as plain text.
- **Native Windows GUI** — built directly on the Win32 API (no external GUI framework), including a native file picker and custom popup prompts for key verification.

---
 🧠 How It Works — The XOR Cipher

The tool is built on one core property of the XOR bitwise operator:

```
A ⊕ B ⊕ B = A
```

XOR-ing data with a key scrambles it. XOR-ing the result with the **same key again** restores the original data exactly. This means encryption and decryption are literally the same operation — which is what makes a lightweight, self-contained locker like this possible.

> **Note on security:** XOR with a repeating key is **not cryptographically secure** against a determined attacker. This project is intentionally scoped as a learning tool and a convenient way to deter casual access to a file — not as a replacement for industry-standard encryption (e.g. AES). See [Limitations](#-limitations) below.

---

🖥️ How to Use It

A native Windows desktop app with:
- **File** field + **Browse...** button (opens any location — Desktop, Downloads, Documents, etc.)
- **Key** field
- **Reserve Key** / **Reset Key** buttons
- **Lock File** / **Unlock File** buttons
- A live status bar reporting the result of every action

---

 🛠️ Tools & Technologies

| Category | Technology |
|---|---|
| Language | C++17 |
| GUI Framework | Win32 API (`windows.h`) — native, no external dependencies |
| File Dialogs | Common Dialogs (`comdlg32`) — `GetOpenFileNameA` |
| Compiler | g++ (MinGW-w64 / MSYS2) |
| Core Libraries | `<fstream>`, `<vector>`, `<string>`, `<map>`, `<sstream>` (STL) |
| Hashing | Custom FNV-1a implementation (stable across compiler/library versions) |

---

 🚀 Building From Source

 Prerequisites
- A C++17-capable compiler (g++ via [MSYS2](https://www.msys2.org/) or MinGW-w64 recommended)

Build
bash
g++ -std=c++17 -o XOR_FileLocker.exe XOR_FileLocker.cpp -mwindows -lcomdlg32
./XOR_FileLocker.exe
```

 `-mwindows` builds it as a windowed app (no console window behind it)
 `-lcomdlg32` links the library needed for the native file picker

A precompiled `XOR_FileLocker.exe` is also included in this repo if you'd rather skip building it yourself.

---

📁 Project Structure

```
├── XOR_FileLocker.cpp     # Win32 GUI source code
├── XOR_FileLocker.exe     # Precompiled Windows executable
└── README.md
```

---

✅ Testing

Core logic (key format validation, keystore reserve/match behavior, hash stability, obfuscation round-trip, reset flow, and lock-state tracking) was verified independently during development, using a standalone test harness, before being wired into the GUI — catching several real bugs (e.g. an unstable hash function, and a lock/unlock "toggle" bug) prior to integration.


 ⚠️ Limitations
- XOR with a repeating key is not cryptographically secure — it can be broken with frequency analysis or known-plaintext attacks by a determined attacker.
- The keystore's obfuscation key is embedded in the compiled binary; this deters casual tampering (e.g. opening the file in Notepad) but not reverse engineering.
- FNV-1a is a fast general-purpose hash, not a password-hashing algorithm — a production system would use something like bcrypt or PBKDF2.
- Currently Windows-only (built on the Win32 API).
  
 🔮 Future Enhancements
 
- Upgrade the cipher to AES for real cryptographic strength
- Replace FNV-1a with a proper password-hashing scheme
- Support locking multiple files or entire folders at once
- Cross-platform GUI (e.g. Qt) alongside the Win32 version
  
📄 License
This project was built for educational purposes as part of a software engineering course/portfolio.
