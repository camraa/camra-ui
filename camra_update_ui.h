// camra_update_ui.h - bouton de mise à jour (Dear ImGui + macui.h), à placer dans la barre latérale.
//   camra::UpdateButton(largeur, hauteur, couleur, "Camra-Voice.exe", "Camra-Voice-Setup.exe", QuitApp);
// N'affiche rien tant qu'aucune version plus récente n'est publiée.
#pragma once
#include <string>
#include "imgui.h"
#include "macui.h"
#include "camra_update.h"

namespace camra {

// quit : ferme l'app proprement (sauvegarde comprise) ; FinishAtExit() la relance ensuite.
inline bool UpdateButton(float w, float h, ImVec4 color, const char* exeAsset, const char* setupAsset, void (*quit)()) {
    UpdateChecker& u = Updates();
    if (!u.Available()) return false;
    const ImVec2 size(w, h);
    switch (u.GetState()) {
    case UpdateChecker::Idle: {
        std::string label = "Installer la version " + u.Latest() + "###camra_maj";
        if (mac::Pill(label.c_str(), color, size)) u.Install(exeAsset, setupAsset);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Tu as la %s. Le fichier est vérifié (SHA-256) avant d'être installé,\npuis l'app redémarre.",
                              u.Current().c_str());
        break;
    }
    case UpdateChecker::Downloading: {
        std::string label = "Téléchargement... " + std::to_string(u.Progress()) + " %###camra_maj";
        ImGui::BeginDisabled();
        mac::Pill(label.c_str(), color, size);
        ImGui::EndDisabled();
        break;
    }
    case UpdateChecker::Ready:
        if (mac::Pill("Redémarrer pour finir###camra_maj", ImVec4(0.188f, 0.820f, 0.345f, 1.0f), size)) {
            u.RequestRestart();
            if (quit) quit();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Version %s prête : l'app se ferme et se relance.", u.Latest().c_str());
        break;
    case UpdateChecker::Failed:
        if (mac::Pill("Échec : télécharger à la main###camra_maj", ImVec4(1.0f, 0.624f, 0.039f, 1.0f), size)) u.OpenPage();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\nClic : ouvrir la page de téléchargement.", u.Error().c_str());
        break;
    }
    return true;
}

}  // namespace camra
