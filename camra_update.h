// camra_update.h - mises à jour depuis les Releases GitHub du dépôt (public).
//
//   camra::Updates().Start("camraa/voicemod");      // au démarrage : vérifie après 15 s, puis toutes les 6 h
//   camra::Updates().Available() / Latest()         // une version plus récente est publiée
//   camra::Updates().Install("Camra-Voice.exe", "Camra-Voice-Setup.exe");   // sur clic de l'utilisateur
//   camra::Updates().GetState() / Progress()        // Downloading -> Ready (ou Failed)
//   camra::Updates().RequestRestart();  ...quitter l'app normalement...
//   camra::Updates().FinishAtExit();                // TOUT à la fin de wWinMain (après la fermeture du mutex)
//
// Rien n'est installé sans clic. Le fichier téléchargé est vérifié avec le SHA256.txt de la même Release.
//  - exe seul (dossier modifiable) : le nouvel exe remplace l'actuel (l'ancien devient .old, effacé au
//    prochain lancement), puis l'app redémarre.
//  - app installée dans Program Files : l'installateur est lancé en silencieux (Windows demande l'accord
//    administrateur) ; il remplace l'app puis la relance.
// Version actuelle : lue dans les propriétés de l'exe (app.rc, ProductVersion).
// Liens : -lwinhttp -lversion -lbcrypt -lshell32
#pragma once
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include "camra_version.h"

namespace camra {

inline std::wstring Widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

inline std::wstring ExePath() {
    wchar_t path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH * 2);
    return (n && n < MAX_PATH * 2) ? std::wstring(path, n) : L"";
}

// Version de l'exe en cours (ProductVersion de app.rc) : « 1.2.0 » ; "" si illisible.
inline std::string AppVersion() {
    std::wstring path = ExePath();
    if (path.empty()) return "";
    DWORD handle = 0, size = GetFileVersionInfoSizeW(path.c_str(), &handle);
    if (!size) return "";
    std::string buf(size, '\0');
    if (!GetFileVersionInfoW(path.c_str(), 0, size, &buf[0])) return "";
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(&buf[0], L"\\", (void**)&fi, &len) || !fi) return "";
    char out[48];
    snprintf(out, sizeof out, "%u.%u.%u", (unsigned)HIWORD(fi->dwProductVersionMS), (unsigned)LOWORD(fi->dwProductVersionMS),
             (unsigned)HIWORD(fi->dwProductVersionLS));
    return out;
}

// GET https://... (redirections suivies). Écrit dans « file » si non nul, sinon renvoie le corps dans « body ».
// progress : 0..100 si la taille est connue. Faux si erreur, réponse autre que 200 ou plus de maxBytes.
inline bool HttpsGet(const std::wstring& url, std::string* body, HANDLE file, size_t maxBytes,
                     std::atomic<int>* progress = nullptr) {
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof uc;
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) return false;
    std::wstring ua = L"Camra/" + Widen(AppVersion());
    HINTERNET s = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return false;
    WinHttpSetTimeouts(s, 10000, 10000, 15000, 30000);
    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    bool ok = r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json, application/octet-stream\r\n", (DWORD)-1L,
                                      WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
                && WinHttpReceiveResponse(r, nullptr);
    DWORD status = 0, sz = sizeof status;
    if (ok) ok = WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                     &status, &sz, WINHTTP_NO_HEADER_INDEX) && status == 200;
    DWORD total = 0;
    sz = sizeof total;
    if (ok && !WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                   &total, &sz, WINHTTP_NO_HEADER_INDEX)) total = 0;
    size_t got = 0;
    std::string chunk;
    while (ok) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(r, &avail)) { ok = false; break; }
        if (avail == 0) break;
        if (got + avail > maxBytes) { ok = false; break; }
        chunk.resize(avail);
        DWORD read = 0;
        if (!WinHttpReadData(r, &chunk[0], avail, &read)) { ok = false; break; }
        if (file) {
            DWORD w = 0;
            if (!WriteFile(file, chunk.data(), read, &w, nullptr) || w != read) { ok = false; break; }
        } else if (body) {
            body->append(chunk.data(), read);
        }
        got += read;
        if (progress && total) *progress = (int)(got * 100 / total);
    }
    if (ok && total && got != total) ok = false;
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}

// SHA-256 d'un fichier en hexadécimal minuscule ; "" si illisible.
inline std::string FileSha256(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "";
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    std::string hex;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        std::string buf(1 << 16, '\0');
        DWORD read = 0;
        bool ok = true;
        while (ok && ReadFile(f, &buf[0], (DWORD)buf.size(), &read, nullptr) && read > 0)
            ok = BCryptHashData(h, (PUCHAR)&buf[0], read, 0) == 0;
        unsigned char digest[32];
        if (ok && BCryptFinishHash(h, digest, 32, 0) == 0) {
            static const char* d = "0123456789abcdef";
            for (unsigned char b : digest) { hex += d[b >> 4]; hex += d[b & 15]; }
        }
    }
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    return hex;
}

// Vrai si on peut écrire dans le dossier (exe seul : oui ; Program Files sans droits admin : non).
inline bool DirWritable(const std::wstring& dir) {
    std::wstring probe = dir + L"\\.camra_test_" + std::to_wstring(GetCurrentProcessId());
    HANDLE f = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    CloseHandle(f);
    return true;
}

class UpdateChecker {
public:
    enum State { Idle, Downloading, Ready, Failed };

    // repo : « propriétaire/dépôt » (public). Un seul appel suffit ; les suivants sont ignorés.
    void Start(const char* repo) {
        std::lock_guard<std::mutex> l(mx_);
        if (started_) return;
        started_ = true;
        repo_ = repo;
        current_ = ParseVersion(AppVersion());
        DeleteFileW((ExePath() + L".old").c_str());     // reste de la mise à jour précédente
        std::thread([this] { Loop(); }).detach();       // l'objet vit jusqu'à la fin du programme (Updates())
    }
    void Stop() {
        { std::lock_guard<std::mutex> l(mx_); stop_ = true; }
        cv_.notify_all();
    }
    bool Available() const { return available_.load(); }
    std::string Latest() const { std::lock_guard<std::mutex> l(mx_); return latest_; }
    std::string Current() const { std::lock_guard<std::mutex> l(mx_); return ToString(current_); }
    std::string Error() const { std::lock_guard<std::mutex> l(mx_); return error_; }
    State GetState() const { return (State)state_.load(); }
    int Progress() const { return progress_.load(); }
    std::string Page() const { std::lock_guard<std::mutex> l(mx_); return "https://github.com/" + repo_ + "/releases/latest"; }
    void OpenPage() const { ShellExecuteW(nullptr, L"open", Widen(Page()).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }

    // Télécharge et prépare la nouvelle version (en arrière-plan). exeAsset / setupAsset : noms des
    // fichiers de la Release (setupAsset peut être nul s'il n'y a pas d'installateur).
    void Install(const char* exeAsset, const char* setupAsset) {
        int expected = Idle;
        if (!state_.compare_exchange_strong(expected, Downloading)) {
            expected = Failed;      // nouvel essai après un échec
            if (!state_.compare_exchange_strong(expected, Downloading)) return;
        }
        progress_ = 0;
        std::string exe = exeAsset ? exeAsset : "", setup = setupAsset ? setupAsset : "";
        std::thread([this, exe, setup] {
            std::string err = Prepare(exe, setup);
            std::lock_guard<std::mutex> l(mx_);
            error_ = err;
            state_ = err.empty() ? Ready : Failed;
        }).detach();
    }

    // À appeler quand l'utilisateur clique « Redémarrer », juste avant de quitter l'app normalement.
    void RequestRestart() { restart_ = true; }

    // Tout à la fin de wWinMain : relance la nouvelle version (ou l'installateur) si demandé.
    void FinishAtExit() {
        if (!restart_ || GetState() != Ready) return;
        std::wstring target, args;
        bool admin;
        { std::lock_guard<std::mutex> l(mx_); target = target_; admin = viaInstaller_; }
        if (admin) {
            // installateur NSIS en silencieux : il ferme l'app, la remplace et la relance (onInstSuccess)
            ShellExecuteW(nullptr, L"runas", target.c_str(), L"/S", nullptr, SW_SHOWNORMAL);
        } else {
            STARTUPINFOW si = {};
            si.cb = sizeof si;
            PROCESS_INFORMATION pi = {};
            std::wstring cmd = L"\"" + target + L"\"";
            if (CreateProcessW(target.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
        }
    }

private:
    void Loop() {
        auto wait = std::chrono::seconds(15);      // ne ralentit pas le démarrage
        for (;;) {
            {
                std::unique_lock<std::mutex> l(mx_);
                if (cv_.wait_for(l, wait, [this] { return stop_; })) return;
            }
            Check();
            wait = std::chrono::hours(6);
        }
    }
    void Check() {
        std::string repo;
        Version current;
        { std::lock_guard<std::mutex> l(mx_); repo = repo_; current = current_; }
        std::string json;
        if (!HttpsGet(Widen("https://api.github.com/repos/" + repo + "/releases/latest"), &json, nullptr, 1u << 20)) return;
        Version latest = ParseVersion(LatestTag(json));
        if (IsNewer(latest, current)) {
            std::lock_guard<std::mutex> l(mx_);
            latest_ = ToString(latest);
            available_ = true;
        }
    }

    // Renvoie "" si tout est prêt, sinon le message d'erreur à afficher.
    std::string Prepare(const std::string& exeAsset, const std::string& setupAsset) {
        std::string repo, tag;
        { std::lock_guard<std::mutex> l(mx_); repo = repo_; tag = "v" + latest_; }
        if (tag == "v") return "aucune nouvelle version";
        std::wstring exe = ExePath();
        if (exe.empty()) return "chemin de l'app introuvable";
        std::wstring dir = exe.substr(0, exe.find_last_of(L"\\/"));
        bool inPlace = DirWritable(dir);
        std::string asset = inPlace ? exeAsset : setupAsset;
        if (asset.empty()) return "dossier protégé : installe la nouvelle version depuis la page";
        std::string base = "https://github.com/" + repo + "/releases/download/" + tag + "/";

        std::string sums;
        if (!HttpsGet(Widen(base + "SHA256.txt"), &sums, nullptr, 64 * 1024)) return "SHA256.txt introuvable";
        std::string expected = ExpectedHash(sums, asset);
        if (expected.empty()) return "empreinte de " + asset + " absente de SHA256.txt";

        std::wstring dest;
        if (inPlace) {
            dest = exe + L".new";
        } else {
            wchar_t tmp[MAX_PATH];
            GetTempPathW(MAX_PATH, tmp);
            dest = std::wstring(tmp) + Widen(asset);
        }
        HANDLE f = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return "impossible d'écrire le fichier téléchargé";
        bool ok = HttpsGet(Widen(base + asset), nullptr, f, 512u << 20, &progress_);
        CloseHandle(f);
        if (!ok) { DeleteFileW(dest.c_str()); return "téléchargement interrompu"; }
        if (FileSha256(dest) != expected) { DeleteFileW(dest.c_str()); return "fichier téléchargé modifié ou abîmé (empreinte différente)"; }

        if (inPlace) {
            // Windows permet de renommer un exe en cours d'exécution : l'ancien devient .old
            std::wstring old = exe + L".old";
            DeleteFileW(old.c_str());
            if (!MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(dest.c_str()); return "remplacement impossible"; }
            if (!MoveFileExW(dest.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                MoveFileExW(old.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING);
                DeleteFileW(dest.c_str());
                return "remplacement impossible";
            }
        }
        std::lock_guard<std::mutex> l(mx_);
        target_ = inPlace ? exe : dest;
        viaInstaller_ = !inPlace;
        progress_ = 100;
        return "";
    }

    mutable std::mutex mx_;
    std::condition_variable cv_;
    std::string repo_, latest_, error_;
    std::wstring target_;
    Version current_;
    bool started_ = false, stop_ = false, viaInstaller_ = false;
    std::atomic<bool> available_{ false }, restart_{ false };
    std::atomic<int> state_{ Idle }, progress_{ 0 };
};

// Instance unique, jamais détruite : les fils d'arrière-plan peuvent finir tranquillement à la fermeture.
inline UpdateChecker& Updates() {
    static UpdateChecker* u = new UpdateChecker();
    return *u;
}

}  // namespace camra
