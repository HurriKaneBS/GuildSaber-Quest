#pragma once

#include "GS_PlayerCard.hpp"

#include <CP_SDK/XUI/XUI.hpp>
#include <CP_SDK_BS/UI/HMUIViewFlowCoordinator.hpp>
#include <CP_SDK_BS/UI/ViewController.hpp>

#include <UnityEngine/GameObject.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace GS {

    ////////////////////////////////////////////////////////////////////////////
    // PlaylistDownloader (downloads guild playlists as .bplist files)
    ////////////////////////////////////////////////////////////////////////////

    class PlaylistDownloader
    {
        public:
            static PlaylistDownloader& Instance();

            bool        IsDownloading() const { return m_IsDownloading; }
            std::string GetGuildPlaylistsPath(const GuildExtended& p_Guild) const;

            void DownloadPlaylistsAsync(int p_RangeMin, int p_RangeMax, std::optional<int> p_CategoryId);

            std::function<void(const std::string& p_Category, const std::string& p_LevelName, bool p_Success)> OnUniquePlaylistDownloadCompleted;
            std::function<void(int p_SuccessCount, int p_FailCount)>                                               OnPlaylistsDownloadCompleted;
            std::function<void(const std::string& p_Message)>                                                      OnDownloadError;

        private:
            void DownloadCoverAsync(const std::string& p_Url, const std::string& p_Directory, std::function<void()> p_Next);
            void FailDownload(const std::string& p_Message);

            bool m_IsDownloading = false;
    };

    ////////////////////////////////////////////////////////////////////////////
    // Playlist folder manager (Quest folder view)
    ////////////////////////////////////////////////////////////////////////////

    struct PlaylistFolderEntry
    {
        std::string name;
        std::string path;
        std::string coverPath;
        int         playlistCount = 0;
    };

    struct PlaylistFileEntry
    {
        std::string title;
        std::string fileName;
        std::string path;
        int         songCount = 0;
    };

    class PlaylistFolderManager
    {
        public:
            static PlaylistFolderManager& Instance();
            static std::string RootPath();

            std::vector<PlaylistFolderEntry> ListGuildFolders() const;
            std::vector<PlaylistFolderEntry> ListCategoryFolders(const std::string& p_GuildFolderPath) const;
            std::vector<PlaylistFileEntry>   ListPlaylists(const std::string& p_CategoryFolderPath) const;

            std::string GetSelection() const;
            static std::string GetSelectionLabel(const std::string& p_Selection);

            int ApplySelection(const std::string& p_Selection);
            int ResyncActive();
    };


    ////////////////////////////////////////////////////////////////////////////
    // Playlist downloader view + coordinator
    ////////////////////////////////////////////////////////////////////////////

    struct PlaylistCategoryEntry
    {
        std::shared_ptr<CP_SDK::XUI::XUIHLayout>            root;
        std::shared_ptr<CP_SDK::XUI::XUIText>              name;
        std::shared_ptr<CP_SDK::XUI::XUISecondaryButton>   button;
        int                                                 categoryId = -1;
    };

    class PlaylistDownloaderViewController : public CP_SDK_BS::UI::ViewController
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", PlaylistDownloaderViewController, CP_SDK_BS::UI::ViewController);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(PlaylistDownloaderViewController);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(PlaylistDownloaderViewController);

        public:

            std::function<void()> OnResultsModalClosed;
            std::function<void()> OnOpenFolders;

        private:
            void OnViewCreation_Impl();
            void OnViewActivation_Impl();

            void DeleteGuildsPlaylists();
            void RangeDownloadToggleChanged(bool p_Value);
            void RangeDownloadValueChanged(float p_Value);
            void UniquePlaylistsDownloadFinished(const std::string& p_Category, const std::string& p_LevelName, bool p_Success);
            void DownloadFinished(int p_SuccessCount, int p_FailCount);
            void DownloadAllClicked();
            void DownloadCategoryClicked(int p_CategoryId);
            void StartDownload(int p_RangeMin, int p_RangeMax, std::optional<int> p_CategoryId);
            void SetDownloadControls(bool p_Interactable);
            void TaskFinished();

            std::shared_ptr<CP_SDK::XUI::XUIVLayout>             m_CategoriesListLayout;
            std::shared_ptr<CP_SDK::XUI::XUISecondaryButton>     m_DeleteAllButton;
            std::shared_ptr<CP_SDK::XUI::XUISecondaryButton>     m_DownloadAllButton;
            std::shared_ptr<CP_SDK::XUI::XUIText>                m_GuildNameText;
            std::shared_ptr<CP_SDK::XUI::XUISlider>              m_RangeDownloadMaxSlider;
            std::shared_ptr<CP_SDK::XUI::XUISlider>              m_RangeDownloadMinSlider;
            std::shared_ptr<CP_SDK::XUI::XUIToggle>              m_RangeDownloadToggle;
            std::shared_ptr<CP_SDK::XUI::XUIText>                m_UniquePlaylistDownloadedText;

            std::vector<PlaylistCategoryEntry>                   m_CategoryViews;
    };


    ////////////////////////////////////////////////////////////////////////////
    // Playlist folders view (folder system with icons)
    ////////////////////////////////////////////////////////////////////////////

    class PlaylistFoldersViewController : public CP_SDK_BS::UI::ViewController
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", PlaylistFoldersViewController, CP_SDK_BS::UI::ViewController);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(PlaylistFoldersViewController);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(PlaylistFoldersViewController);

        public:
            std::function<void()> OnOpenDownloader;

        private:
            enum class EPage
            {
                Root,
                Guild,
                Category,
            };

            void OnViewCreation_Impl();
            void OnViewActivation_Impl();

            void ClearRows();
            void Refresh();
            void RefreshHeader();
            void OpenGuild(const PlaylistFolderEntry& p_Entry);
            void OpenCategory(const PlaylistFolderEntry& p_Entry);
            void GoBack();
            void BuildFolderGrid(const std::vector<PlaylistFolderEntry>& p_Entries, bool p_IsGuildLevel);
            void AddEmptyRow(const std::string& p_Message);
            void AddPlaylistRow(const PlaylistFileEntry& p_Entry);
            void ActivateSelection(const std::string& p_Selection);
            void HideFromBeatSaber();
            void RefreshSongLists();

            bool        m_Ready = false;
            EPage       m_Page = EPage::Root;
            std::string m_GuildName;
            std::string m_GuildPath;
            std::string m_CategoryName;
            std::string m_CategoryPath;

            std::shared_ptr<CP_SDK::XUI::XUIText>                   m_TitleText;
            std::shared_ptr<CP_SDK::XUI::XUIText>                   m_StatusText;
            std::shared_ptr<CP_SDK::XUI::XUISecondaryButton>        m_BackButton;
            std::shared_ptr<CP_SDK::XUI::XUISecondaryButton>        m_ActionButton;
            std::shared_ptr<CP_SDK::XUI::XUISecondaryButton>        m_HideButton;
            std::shared_ptr<CP_SDK::XUI::XUIVScrollView>            m_Scroll;
            std::vector<CP_SDK::Utils::MonoPtr<UnityEngine::GameObject>> m_RowObjects;
    };


    class PlaylistDownloaderFlowCoordinator : public CP_SDK_BS::UI::HMUIViewFlowCoordinator
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", PlaylistDownloaderFlowCoordinator, CP_SDK_BS::UI::HMUIViewFlowCoordinator);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(PlaylistDownloaderFlowCoordinator);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(PlaylistDownloaderFlowCoordinator);

        public:
            static PlaylistDownloaderFlowCoordinator* Instance();

            void Show();
            void ShowFoldersView();
            void ShowDownloaderView();

        private:
            void EnsureViews();

            CP_SDK::Utils::MonoPtr<PlaylistDownloaderViewController> m_View;
            CP_SDK::Utils::MonoPtr<PlaylistFoldersViewController>    m_FoldersView;
    };


}

CP_SDK_IL2CPP_INHERIT_HELPERS(GS::PlaylistDownloaderViewController);
CP_SDK_IL2CPP_INHERIT_HELPERS(GS::PlaylistFoldersViewController);
CP_SDK_IL2CPP_INHERIT_HELPERS(GS::PlaylistDownloaderFlowCoordinator);
