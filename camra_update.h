// camra_update.h - prévient quand une nouvelle version est publiée dans les Releases GitHub du dépôt.
// Ne télécharge rien tout seul : indique seulement la version et ouvre la page de téléchargement.
//
//   camra::Updates().Start("camraa/voicemod");      // au démarrage (vérifie après 15 s, puis toutes les 6 h)
//   if (camra::Updates().Available()) ...           // dans l'interface : camra::Updates().Latest()
//   camra::Updates().OpenPage();                    // bouton « Télécharger »
//
// Version actuelle : lue dans les propriétés de l'exe (app.rc, ProductVersion). Liens : -lwinhttp -lversion
#pragma once
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include "camra_version.h"

namespace camra {

// Version de l'exe en cours (ProductVersion de app.rc) : « 1.2.0 » ; "" si illisible.
inline std::string AppVersion() {
    wchar_t path[MAX_PATH];
    if (!GetModuleFileNameW(nullptr, path, MAX_PATH)) return "";
    DWORD handle = 0, size = GetFileVersionInfoSizeW(path, &handle);
    if (!size) return "";
    std::string buf(size, '\0');
    if (!GetFileVersionInfoW(path, 0, size, &buf[0])) return "";
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(&buf[0], L"\\", (void**)&fi, &len) || !fi) return "";
    char out[48];
    snprintf(out, sizeof out, "%u.%u.%u", (unsigned)HIWORD(fi->dwProductVersionMS), (unsigned)LOWORD(fi->dwProductVersionMS),
             (unsigned)HIWORD(fi->dwProductVersionLS));
    return out;
}

// GET https://<host><path> ; "" en cas d'erreur, de réponse autre que 200 ou de plus de 1 Mo.
inline std::string HttpsGet(const wchar_t* host, const std::wstring& path, const std::wstring& userAgent) {
    std::string body;
    HINTERNET s = WinHttpOpen(userAgent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return body;
    WinHttpSetTimeouts(s, 8000, 8000, 8000, 8000);
    HINTERNET c = WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    bool ok = r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json\r\n", (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
                && WinHttpReceiveResponse(r, nullptr);
    if (ok) {
        DWORD status = 0, sz = sizeof status;
        ok = WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX)
             && status == 200;
    }
    while (ok) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(r, &avail) || avail == 0) break;
        if (body.size() + avail > (1u << 20)) { body.clear(); break; }
        size_t at = body.size();
        body.resize(at + avail);
        DWORD read = 0;
        if (!WinHttpReadData(r, &body[at], avail, &read)) { body.clear(); break; }
        body.resize(at + read);
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return body;
}

class UpdateChecker {
public:
    // repo : « propriétaire/dépôt » (public). Un seul appel suffit ; les suivants sont ignorés.
    void Start(const char* repo) {
        std::lock_guard<std::mutex> l(mx_);
        if (started_) return;
        started_ = true;
        repo_ = repo;
        current_ = ParseVersion(AppVersion());
        std::thread([this] { Loop(); }).detach();   // l'objet vit jusqu'à la fin du programme (Updates())
    }
    void Stop() {
        { std::lock_guard<std::mutex> l(mx_); stop_ = true; }
        cv_.notify_all();
    }
    bool Available() const { return available_.load(); }
    std::string Latest() const { std::lock_guard<std::mutex> l(mx_); return latest_; }
    std::string Current() const { std::lock_guard<std::mutex> l(mx_); return ToString(current_); }
    std::string Page() const { std::lock_guard<std::mutex> l(mx_); return "https://github.com/" + repo_ + "/releases/latest"; }
    void OpenPage() const {
        std::string u = Page();
        ShellExecuteW(nullptr, L"open", std::wstring(u.begin(), u.end()).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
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
        std::wstring path = L"/repos/" + std::wstring(repo.begin(), repo.end()) + L"/releases/latest";
        std::string ua = repo.substr(repo.find('/') + 1) + "/" + ToString(current);
        Version latest = ParseVersion(LatestTag(HttpsGet(L"api.github.com", path, std::wstring(ua.begin(), ua.end()))));
        if (IsNewer(latest, current)) {
            std::lock_guard<std::mutex> l(mx_);
            latest_ = ToString(latest);
            available_ = true;
        }
    }

    mutable std::mutex mx_;
    std::condition_variable cv_;
    std::string repo_, latest_;
    Version current_;
    bool started_ = false, stop_ = false;
    std::atomic<bool> available_{ false };
};

// Instance unique, jamais détruite : le fil de vérification peut finir tranquillement à la fermeture.
inline UpdateChecker& Updates() {
    static UpdateChecker* u = new UpdateChecker();
    return *u;
}

}  // namespace camra
