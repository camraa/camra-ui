// camra_version.h - numéros de version x.y.z et réponse de l'API GitHub (sans Windows : testable partout)
#pragma once
#include <cctype>
#include <cstdio>
#include <string>

namespace camra {

struct Version {
    int major = 0, minor = 0, patch = 0;
    bool ok = false;
};

// Premier « x.y.z » trouvé : « v1.2.0 », « 1.2.0 », « 1.2.0.0 », « Camra Voice 1.2.0 »... ; ok = false sinon.
inline Version ParseVersion(const std::string& s) {
    for (size_t i = 0; i < s.size(); i++) {
        if (!isdigit((unsigned char)s[i]) || (i > 0 && isdigit((unsigned char)s[i - 1]))) continue;
        Version v;
        int used = 0;
        if (sscanf(s.c_str() + i, "%d.%d.%d%n", &v.major, &v.minor, &v.patch, &used) == 3 && used > 0) {
            v.ok = true;
            return v;
        }
    }
    return Version();
}

inline int Compare(const Version& a, const Version& b) {
    if (a.major != b.major) return a.major < b.major ? -1 : 1;
    if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
    if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
    return 0;
}

// Vrai seulement si les deux versions sont lisibles et que « latest » est plus récente.
inline bool IsNewer(const Version& latest, const Version& current) {
    return latest.ok && current.ok && Compare(latest, current) > 0;
}

inline std::string ToString(const Version& v) {
    if (!v.ok) return "";
    char b[48];
    snprintf(b, sizeof b, "%d.%d.%d", v.major, v.minor, v.patch);
    return b;
}

// Valeur de « tag_name » dans la réponse de https://api.github.com/repos/<dépôt>/releases/latest ; "" sinon.
inline std::string LatestTag(const std::string& json) {
    size_t k = json.find("\"tag_name\"");
    if (k == std::string::npos) return "";
    size_t colon = json.find(':', k + 10);
    if (colon == std::string::npos) return "";
    size_t q1 = json.find('"', colon + 1);
    if (q1 == std::string::npos) return "";
    size_t q2 = json.find('"', q1 + 1);
    if (q2 == std::string::npos) return "";
    return json.substr(q1 + 1, q2 - q1 - 1);
}

// Empreinte SHA-256 (64 caractères hexadécimaux, minuscules) d'un fichier dans un SHA256.txt
// au format de sha256sum (« empreinte  nom » ou « empreinte *nom ») ; "" s'il n'y est pas.
inline std::string ExpectedHash(const std::string& sums, const std::string& name) {
    size_t pos = 0;
    while (pos < sums.size()) {
        size_t end = sums.find('\n', pos);
        if (end == std::string::npos) end = sums.size();
        std::string line = sums.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.size() < 66) continue;
        std::string hash = line.substr(0, 64), rest = line.substr(64);
        size_t i = 0;
        while (i < rest.size() && (rest[i] == ' ' || rest[i] == '*')) i++;
        if (i == 0 || rest.substr(i) != name) continue;
        bool hex = true;
        for (char& c : hash) {
            c = (char)tolower((unsigned char)c);
            if (!isxdigit((unsigned char)c)) hex = false;
        }
        if (hex) return hash;
    }
    return "";
}

}  // namespace camra
