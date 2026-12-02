# camra-ui

Code commun de **Camra Voice** (`camraa/voicemod`) et **Camra Software** (`camraa/macro`).

| Fichier | Contenu |
|---|---|
| `macui.h` | habillage façon macOS pour Dear ImGui (fenêtre sans cadre, pastilles, interrupteurs, barre latérale) |
| `camra_update.h` | mises à jour : vérifie les Releases GitHub, télécharge, vérifie le SHA-256 et installe la nouvelle version (liens : `-lwinhttp -lversion -lbcrypt`) |
| `camra_update_ui.h` | le bouton correspondant (Installer → Téléchargement → Redémarrer) |
| `camra_version.h` | lecture et comparaison des numéros de version (testé : `tests/version_test.cpp`) |

## Utilisation

Les deux logiciels téléchargent ce dépôt à une version figée (`CAMRA_UI_REV` dans `build.sh` et `BUILD.bat`),
dans `third_party/camra-ui`, comme Dear ImGui. Pour leur donner une modification faite ici : envoie-la,
puis mets le nouveau commit dans `CAMRA_UI_REV` des deux dépôts.

```cpp
#include "camra_update.h"
camra::Updates().Start("camraa/voicemod");     // au démarrage
if (camra::Updates().Available()) { /* "Version " + camra::Updates().Latest() + " disponible" */ }
camra::UpdateButton(w, h, couleur, "Camra-Voice.exe", "Camra-Voice-Setup.exe", QuitApp);   // barre latérale
camra::Updates().FinishAtExit();               // tout à la fin de wWinMain : relance la nouvelle version
```
