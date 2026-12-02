// Tests de camra_version.h (lancés par GitHub à chaque envoi). g++ -std=c++17 tests/version_test.cpp -I.
#include "camra_version.h"
#include <cstdio>

static int fails = 0;
static void Check(const char* what, bool ok) {
    printf("%s %s\n", ok ? "[OK]   " : "[ECHEC]", what);
    if (!ok) fails++;
}

int main() {
    using namespace camra;
    Version v = ParseVersion("v1.2.0");
    Check("« v1.2.0 » lu", v.ok && v.major == 1 && v.minor == 2 && v.patch == 0);
    Check("« 1.10.3.0 » lu (4e nombre ignoré)", ToString(ParseVersion("1.10.3.0")) == "1.10.3");
    Check("« Camra Voice 2.0.1 » lu", ToString(ParseVersion("Camra Voice 2.0.1")) == "2.0.1");
    Check("tag sans version : illisible", !ParseVersion("installateur").ok && !ParseVersion("").ok);
    Check("« 1.2 » incomplet : illisible", !ParseVersion("1.2").ok);

    Check("1.10.0 plus récente que 1.9.9", IsNewer(ParseVersion("1.10.0"), ParseVersion("1.9.9")));
    Check("2.0.0 plus récente que 1.99.99", IsNewer(ParseVersion("2.0.0"), ParseVersion("1.99.99")));
    Check("même version : rien à faire", !IsNewer(ParseVersion("1.2.0"), ParseVersion("1.2.0")));
    Check("version publiée plus ancienne : rien à faire", !IsNewer(ParseVersion("1.1.0"), ParseVersion("1.2.0")));
    Check("GitHub injoignable : rien à faire", !IsNewer(ParseVersion(""), ParseVersion("1.2.0")));
    Check("version de l'exe illisible : rien à faire", !IsNewer(ParseVersion("9.9.9"), ParseVersion("")));

    Check("tag_name lu", LatestTag("{\"url\":\"x\",\"tag_name\": \"v1.3.0\",\"name\":\"Camra Voice 1.3.0\"}") == "v1.3.0");
    Check("réponse « Not Found » : rien", LatestTag("{\"message\":\"Not Found\"}") == "");
    Check("réponse tronquée : rien", LatestTag("{\"tag_name\": \"v1.3") == "" && LatestTag("") == "");

    const std::string h1(64, 'a'), h2 = std::string(63, 'B') + "c";
    std::string sums = h1 + "  Camra-Voice.exe\n" + h2 + " *Camra-Voice-Setup.exe\r\n";
    Check("empreinte trouvée (format sha256sum)", ExpectedHash(sums, "Camra-Voice.exe") == h1);
    Check("empreinte trouvée (mode binaire *, mise en minuscules)", ExpectedHash(sums, "Camra-Voice-Setup.exe") == std::string(63, 'b') + "c");
    Check("fichier absent : rien", ExpectedHash(sums, "Autre.exe") == "");
    Check("nom proche refusé", ExpectedHash(sums, "Voice.exe") == "");
    Check("empreinte non hexadécimale refusée", ExpectedHash(std::string(64, 'z') + "  a.exe", "a.exe") == "");
    Check("SHA256.txt vide : rien", ExpectedHash("", "a.exe") == "");

    printf("\n%s\n", fails == 0 ? "TOUT EST OK" : "ECHEC(S)");
    return fails == 0 ? 0 : 1;
}
