#pragma once

#include <vector>

#include "GlobalNamespace/BeatmapLevelPack.hpp"

namespace System::Collections::Generic {
    template <typename T> class IReadOnlyList_1;
}

namespace PlaylistCore::FolderView {
    // Replaces the custom songs playlist list with the current folder view when needed.
    bool PrepareList(
        System::Collections::Generic::IReadOnlyList_1<GlobalNamespace::BeatmapLevelPack*>* input,
        int originalSelectedIndex,
        std::vector<GlobalNamespace::BeatmapLevelPack*>& out,
        int& outSelectedIndex
    );

    // Returns true if the pack is a folder tile created by the folder view.
    bool IsFolderPack(GlobalNamespace::BeatmapLevelPack* pack);

    // Handles a click on a folder tile and fills the next display list. Returns true if consumed.
    bool HandleFolderClick(
        GlobalNamespace::BeatmapLevelPack* pack,
        std::vector<GlobalNamespace::BeatmapLevelPack*>& out,
        int& outSelectedIndex
    );

    // Builds the list for the current browse state.
    bool BuildCurrentList(std::vector<GlobalNamespace::BeatmapLevelPack*>& out, int& outSelectedIndex);

    // Resets folder browsing to the root when the level category changes.
    void OnLevelCategorySelected();

    // Drops all state and cover references after a soft restart.
    void Reset();

    // Reloads folder cover sprites on playlist refresh.
    void RefreshCovers();
}
