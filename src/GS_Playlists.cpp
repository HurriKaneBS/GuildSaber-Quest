#include "GS_Playlists.hpp"
#include "GS_Api.hpp"
#include "GS_Assets.hpp"
#include "GS_UIStyle.hpp"
#include "GS_Runtime.hpp"

#include <CP_SDK/XUI/Templates.hpp>
#include <CP_SDK/UI/Components/CSecondaryButton.hpp>
#include <CP_SDK/UI/Components/CText.hpp>
#include <CP_SDK/UI/Components/CToggle.hpp>
#include <CP_SDK/UI/Components/CSlider.hpp>
#include <CP_SDK/UI/Components/CHLayout.hpp>
#include <CP_SDK/UI/Components/CVLayout.hpp>
#include <CP_SDK/UI/Components/CVScrollView.hpp>
#include <CP_SDK_BS/UI/HMUIUIUtils.hpp>
#include <CP_SDK/CPConfig.hpp>

#include <songcore/shared/SongCore.hpp>

#include <TMPro/TextMeshProUGUI.hpp>
#include <UnityEngine/GameObject.hpp>
#include <UnityEngine/RectTransform.hpp>
#include <UnityEngine/Sprite.hpp>
#include <UnityEngine/Transform.hpp>
#include <UnityEngine/UI/ContentSizeFitter.hpp>
#include <UnityEngine/ImageConversion.hpp>
#include <UnityEngine/Object.hpp>
#include <UnityEngine/Texture2D.hpp>
#include <UnityEngine/TextureFormat.hpp>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace CP_SDK::XUI;
using namespace CP_SDK::UI::Components;
using TMPro::FontStyles;
using TMPro::TextAlignmentOptions;
using UnityEngine::Color;
using UnityEngine::TextAnchor;

namespace GS {

    namespace {

        // Quest playlist folder used by the in-game playlist mods/SongCore loader
        constexpr const char* kPlaylistsRoot = "/sdcard/ModData/com.beatgames.beatsaber/Mods/PlaylistManager/Playlists";

        std::string SanitizeFileName(const std::string& p_Name)
        {
            std::string l_Out;
            l_Out.reserve(p_Name.size());
            for (unsigned char l_C : p_Name)
            {
                const bool l_Invalid = l_C < 32
                    || l_C == '"' || l_C == '<' || l_C == '>' || l_C == '|'
                    || l_C == ':' || l_C == '*' || l_C == '?' || l_C == '\\' || l_C == '/';
                l_Out.push_back(l_Invalid ? '_' : static_cast<char>(l_C));
            }
            return l_Out;
        }

        std::string GetPlaylistFileName(const LevelInfo& p_Level, const GuildExtended& p_Guild)
        {
            std::string l_CategoryName;
            if (p_Level.categoryId.has_value())
            {
                for (const auto& l_Category : p_Guild.categories)
                {
                    if (l_Category.id == *p_Level.categoryId)
                    {
                        l_CategoryName = l_Category.name;
                        break;
                    }
                }
            }
            const std::string l_CategoryPart = l_CategoryName.empty() ? "" : (SanitizeFileName(l_CategoryName) + "_");

            std::string l_ContextName;
            for (const auto& l_Context : p_Guild.contexts)
            {
                if (l_Context.id == p_Level.contextId)
                {
                    l_ContextName = l_Context.name;
                    break;
                }
            }

            char l_Order[16];
            snprintf(l_Order, sizeof(l_Order), "%03u", p_Level.order);

            return std::string(l_Order) + "_" + SanitizeFileName(p_Guild.info.name) + "_" + SanitizeFileName(l_ContextName)
                + "_" + l_CategoryPart + SanitizeFileName(p_Level.name) + ".bplist";
        }

        Color BlackBackground()
        {
            return WithAlpha(Col(0.0f, 0.0f, 0.0f, 1.0f), 0.8f);
        }

        constexpr const char* kPlaylistCopyPrefix = "GuildSaber_";
        constexpr const char* kPlaylistSelectionFile = "/sdcard/ModData/com.beatgames.beatsaber/Configs/GuildSaberPlaylists.txt";

        std::string TrimSelection(std::string p_Value)
        {
            while (!p_Value.empty() && (p_Value.front() == ' ' || p_Value.front() == '\t' || p_Value.front() == '\r' || p_Value.front() == '\n'))
                p_Value.erase(p_Value.begin());
            while (!p_Value.empty() && (p_Value.back() == ' ' || p_Value.back() == '\t' || p_Value.back() == '\r' || p_Value.back() == '\n'))
                p_Value.pop_back();
            return p_Value;
        }

        bool IsBplistFile(const std::filesystem::path& p_Path)
        {
            return ToLowerAscii(p_Path.extension().string()) == ".bplist";
        }

        bool IsHiddenName(const std::string& p_Name)
        {
            return !p_Name.empty() && p_Name[0] == '.';
        }

        std::string NormalizeSelection(const std::string& p_Selection)
        {
            std::string l_Out = TrimSelection(p_Selection);
            if (l_Out.empty())
                return "*";
            return l_Out;
        }

        bool IsValidRelativeSelection(const std::string& p_Selection)
        {
            if (p_Selection.empty() || p_Selection[0] == '/' || p_Selection.find('\\') != std::string::npos)
                return false;
            if (p_Selection.find("..") != std::string::npos)
                return false;
            return true;
        }

        std::string ReadSelectionFile()
        {
            std::ifstream l_File(kPlaylistSelectionFile);
            if (!l_File.is_open())
                return "*";
            std::string l_Line;
            std::getline(l_File, l_Line);
            return NormalizeSelection(l_Line);
        }

        void WriteSelectionFile(const std::string& p_Selection)
        {
            std::error_code l_Ec;
            std::filesystem::create_directories("/sdcard/ModData/com.beatgames.beatsaber/Configs", l_Ec);
            std::ofstream l_File(kPlaylistSelectionFile, std::ios::binary | std::ios::trunc);
            if (!l_File.is_open())
            {
                LogW("[GuildSaber/PlaylistManager] Failed to save playlist selection");
                return;
            }
            l_File << p_Selection << "\n";
        }

        std::map<std::string, CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D>> s_CoverCache;

        void InvalidateCoverSprite(const std::string& p_Path)
        {
            s_CoverCache.erase(p_Path);
        }

        UnityEngine::Sprite* GetCoverSprite(const std::string& p_Path)
        {
            if (p_Path.empty())
                return nullptr;

            auto l_It = s_CoverCache.find(p_Path);
            if (l_It != s_CoverCache.end())
                return l_It->second ? GetSpriteForTexture(l_It->second.Ptr()) : nullptr;

            std::error_code l_Ec;
            if (!std::filesystem::is_regular_file(p_Path, l_Ec))
                return nullptr;

            std::ifstream l_File(p_Path, std::ios::binary | std::ios::ate);
            if (!l_File.is_open())
                return nullptr;
            const std::streamoff l_Size = l_File.tellg();
            if (l_Size <= 0 || l_Size > 8 * 1024 * 1024)
                return nullptr;

            std::vector<uint8_t> l_Bytes(static_cast<size_t>(l_Size));
            l_File.seekg(0, std::ios::beg);
            l_File.read(reinterpret_cast<char*>(l_Bytes.data()), static_cast<std::streamsize>(l_Bytes.size()));
            if (!l_File)
                return nullptr;

            auto* l_Texture = UnityEngine::Texture2D::New_ctor(2, 2, UnityEngine::TextureFormat::RGBA32, false);
            if (!l_Texture)
                return nullptr;

            auto* l_Data = ArrayFromBytes(l_Bytes.data(), l_Bytes.size());
            if (!UnityEngine::ImageConversion::LoadImage(l_Texture, l_Data, false))
            {
                UnityEngine::Object::Destroy(l_Texture);
                return nullptr;
            }

            s_CoverCache[p_Path] = l_Texture;
            return GetSpriteForTexture(l_Texture);
        }

        void CollectPlaylistsRecursive(const std::filesystem::path& p_Dir, int p_MaxDepth, std::vector<std::filesystem::path>& p_Out)
        {
            std::error_code l_Ec;
            if (!std::filesystem::is_directory(p_Dir, l_Ec))
                return;

            for (const auto& l_Entry : std::filesystem::directory_iterator(p_Dir, l_Ec))
            {
                const std::string l_Name = l_Entry.path().filename().string();
                if (IsHiddenName(l_Name))
                    continue;

                std::error_code l_E2;
                if (l_Entry.is_regular_file(l_E2))
                {
                    if (IsBplistFile(l_Entry.path()))
                        p_Out.push_back(l_Entry.path());
                }
                else if (p_MaxDepth > 0 && l_Entry.is_directory(l_E2))
                {
                    CollectPlaylistsRecursive(l_Entry.path(), p_MaxDepth - 1, p_Out);
                }
            }
        }

        void ClearManagedCopies()
        {
            const std::filesystem::path l_Root(kPlaylistsRoot);
            std::error_code l_Ec;
            if (!std::filesystem::is_directory(l_Root, l_Ec))
                return;

            std::vector<std::filesystem::path> l_ToRemove;
            const std::string l_Prefix(kPlaylistCopyPrefix);
            for (const auto& l_Entry : std::filesystem::directory_iterator(l_Root, l_Ec))
            {
                std::error_code l_E2;
                if (!l_Entry.is_regular_file(l_E2))
                    continue;
                const std::string l_Name = l_Entry.path().filename().string();
                if (l_Name.rfind(l_Prefix, 0) == 0 && IsBplistFile(l_Entry.path()))
                    l_ToRemove.push_back(l_Entry.path());
            }

            for (const auto& l_Path : l_ToRemove)
            {
                std::error_code l_RemEc;
                std::filesystem::remove(l_Path, l_RemEc);
            }
        }

        std::shared_ptr<XUISecondaryButton> MakeFolderTile(const PlaylistFolderEntry& p_Entry, std::function<void()> p_OnClick)
        {
            UnityEngine::Sprite* l_CoverSprite = nullptr;
            if (!p_Entry.coverPath.empty())
                l_CoverSprite = GetCoverSprite(p_Entry.coverPath);

            const std::string l_DisplayName = Truncate(p_Entry.name, 15);

            auto l_Button = XUISecondaryButton::Make(u"", [p_OnClick]() -> void {
                if (p_OnClick)
                    p_OnClick();
            });
            l_Button->SetWidth(34.0f)->SetHeight(25.0f);
            l_Button->OnReady([l_DisplayName, l_CoverSprite](CSecondaryButton* element) -> void {
                ApplySecondaryButtonStyle(element, 34.0f, 25.0f);

                auto l_FolderIcon = XUIImage::Make(Resources::Instance().FolderSprite());
                l_FolderIcon->SetWidth(12.0f)->SetHeight(10.5f)->SetColor(Col(1.0f, 1.0f, 1.0f, 1.0f));

                std::vector<std::shared_ptr<IXUIElement>> l_IconRowChildren;
                l_IconRowChildren.push_back(l_FolderIcon);
                if (l_CoverSprite)
                {
                    auto l_CoverImage = XUIImage::Make(l_CoverSprite);
                    l_CoverImage->SetWidth(5.5f)->SetHeight(5.5f);
                    l_IconRowChildren.push_back(l_CoverImage);
                }

                auto l_IconRow = XUIHLayout::Make(l_IconRowChildren);
                l_IconRow->SetWidth(31.0f)->SetHeight(11.5f)->SetPadding(0)->SetSpacing(0.8f);
                l_IconRow->OnReady([](CHLayout* x) -> void {
                    x->LElement().Ptr()->set_flexibleHeight(0.0f);
                    x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
                    x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                    x->HOrVLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleCenter);
                });

                auto l_NameText = XUIText::Make(U(l_DisplayName));
                l_NameText->SetFontSize(3.0f)->SetAlign(TextAlignmentOptions::Center)->SetWrapping(false)->SetStyle(FontStyles::Bold);
                l_NameText->OnReady([](CText* x) -> void {
                    x->LElement().Ptr()->set_preferredWidth(31.0f);
                    x->LElement().Ptr()->set_preferredHeight(5.5f);
                    x->LElement().Ptr()->set_flexibleWidth(0.0f);
                    x->LElement().Ptr()->set_flexibleHeight(0.0f);
                });

                auto l_Inner = XUIVLayout::Make({ l_IconRow, l_NameText });
                l_Inner->SetWidth(32.0f)->SetHeight(23.0f)->SetPadding(0)->SetSpacing(0.2f);
                l_Inner->OnReady([](CVLayout* x) -> void {
                    x->LElement().Ptr()->set_flexibleHeight(0.0f);
                    x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                    x->HOrVLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleCenter);
                });
                l_Inner->BuildUI(element->get_transform());
            });
            return l_Button;
        }

    }

    ////////////////////////////////////////////////////////////////////////////
    // PlaylistFolderManager
    ////////////////////////////////////////////////////////////////////////////

    PlaylistFolderManager& PlaylistFolderManager::Instance()
    {
        static PlaylistFolderManager s_Instance;
        return s_Instance;
    }

    std::string PlaylistFolderManager::RootPath()
    {
        return kPlaylistsRoot;
    }

    std::string PlaylistFolderManager::GetSelection() const
    {
        return NormalizeSelection(ReadSelectionFile());
    }

    std::string PlaylistFolderManager::GetSelectionLabel(const std::string& p_Selection)
    {
        const std::string l_Sel = NormalizeSelection(p_Selection);
        if (l_Sel == "*")
            return "All GuildSaber playlists";
        if (l_Sel == "none")
            return "Hidden";
        const size_t l_Slash = l_Sel.find('/');
        if (l_Slash == std::string::npos)
            return l_Sel + " (all categories)";
        return l_Sel.substr(0, l_Slash) + " / " + l_Sel.substr(l_Slash + 1);
    }

    std::vector<PlaylistFolderEntry> PlaylistFolderManager::ListCategoryFolders(const std::string& p_GuildFolderPath) const
    {
        std::vector<PlaylistFolderEntry> l_Out;
        const std::filesystem::path l_GuildPath(p_GuildFolderPath);
        std::error_code l_Ec;
        if (!std::filesystem::is_directory(l_GuildPath, l_Ec))
            return l_Out;

        for (const auto& l_Entry : std::filesystem::directory_iterator(l_GuildPath, l_Ec))
        {
            std::error_code l_E2;
            if (!l_Entry.is_directory(l_E2))
                continue;
            const std::string l_Name = l_Entry.path().filename().string();
            if (IsHiddenName(l_Name))
                continue;

            PlaylistFolderEntry l_Folder;
            l_Folder.name = l_Name;
            l_Folder.path = l_Entry.path().string();
            l_Folder.coverPath = (l_Entry.path() / "cover.png").string();

            std::error_code l_FolderEc;
            for (const auto& l_File : std::filesystem::directory_iterator(l_Entry.path(), l_FolderEc))
            {
                std::error_code l_F3;
                if (l_File.is_regular_file(l_F3) && IsBplistFile(l_File.path()))
                    l_Folder.playlistCount++;
            }

            const bool l_HasCover = std::filesystem::is_regular_file(l_Entry.path() / "cover.png");
            if (l_Folder.playlistCount == 0 && !l_HasCover)
                continue;
            l_Out.push_back(std::move(l_Folder));
        }

        std::sort(l_Out.begin(), l_Out.end(), [](const PlaylistFolderEntry& p_A, const PlaylistFolderEntry& p_B) {
            return ToLowerAscii(p_A.name) < ToLowerAscii(p_B.name);
        });
        return l_Out;
    }

    std::vector<PlaylistFolderEntry> PlaylistFolderManager::ListGuildFolders() const
    {
        std::vector<PlaylistFolderEntry> l_Out;
        const std::filesystem::path l_Root(kPlaylistsRoot);
        std::error_code l_Ec;
        if (!std::filesystem::is_directory(l_Root, l_Ec))
            return l_Out;

        for (const auto& l_Entry : std::filesystem::directory_iterator(l_Root, l_Ec))
        {
            std::error_code l_E2;
            if (!l_Entry.is_directory(l_E2))
                continue;
            const std::string l_Name = l_Entry.path().filename().string();
            if (IsHiddenName(l_Name))
                continue;

            auto l_Categories = ListCategoryFolders(l_Entry.path().string());
            if (l_Categories.empty() && !std::filesystem::is_regular_file(l_Entry.path() / "cover.png"))
                continue;

            PlaylistFolderEntry l_Folder;
            l_Folder.name = l_Name;
            l_Folder.path = l_Entry.path().string();
            l_Folder.coverPath = (l_Entry.path() / "cover.png").string();
            for (const auto& l_Category : l_Categories)
                l_Folder.playlistCount += l_Category.playlistCount;
            l_Out.push_back(std::move(l_Folder));
        }

        std::sort(l_Out.begin(), l_Out.end(), [](const PlaylistFolderEntry& p_A, const PlaylistFolderEntry& p_B) {
            return ToLowerAscii(p_A.name) < ToLowerAscii(p_B.name);
        });
        return l_Out;
    }

    std::vector<PlaylistFileEntry> PlaylistFolderManager::ListPlaylists(const std::string& p_CategoryFolderPath) const
    {
        std::vector<PlaylistFileEntry> l_Out;
        const std::filesystem::path l_Folder(p_CategoryFolderPath);
        std::error_code l_Ec;
        if (!std::filesystem::is_directory(l_Folder, l_Ec))
            return l_Out;

        for (const auto& l_Entry : std::filesystem::directory_iterator(l_Folder, l_Ec))
        {
            std::error_code l_E2;
            if (!l_Entry.is_regular_file(l_E2) || !IsBplistFile(l_Entry.path()))
                continue;

            PlaylistFileEntry l_Playlist;
            l_Playlist.fileName = l_Entry.path().filename().string();
            l_Playlist.path = l_Entry.path().string();
            l_Playlist.title = l_Entry.path().stem().string();

            std::ifstream l_File(l_Entry.path(), std::ios::binary);
            if (l_File.is_open())
            {
                std::stringstream l_Buffer;
                l_Buffer << l_File.rdbuf();
                const std::string l_Text = l_Buffer.str();
                rapidjson::Document l_Doc;
                l_Doc.Parse(l_Text.c_str(), l_Text.size());
                if (!l_Doc.HasParseError() && l_Doc.IsObject())
                {
                    const std::string l_Title = JStr(l_Doc, "playlistTitle");
                    if (!l_Title.empty())
                        l_Playlist.title = l_Title;
                    const auto* l_Songs = JFind(l_Doc, "songs");
                    if (l_Songs && l_Songs->IsArray())
                        l_Playlist.songCount = static_cast<int>(l_Songs->Size());
                }
            }

            l_Out.push_back(std::move(l_Playlist));
        }

        std::sort(l_Out.begin(), l_Out.end(), [](const PlaylistFileEntry& p_A, const PlaylistFileEntry& p_B) {
            return p_A.fileName < p_B.fileName;
        });
        return l_Out;
    }

    int PlaylistFolderManager::ApplySelection(const std::string& p_Selection)
    {
        const std::string l_Sel = NormalizeSelection(p_Selection);
        if (l_Sel != "*" && l_Sel != "none" && !IsValidRelativeSelection(l_Sel))
            return -1;

        const std::filesystem::path l_Root(kPlaylistsRoot);
        std::vector<std::filesystem::path> l_Sources;
        if (l_Sel == "*")
        {
            CollectPlaylistsRecursive(l_Root, 2, l_Sources);
        }
        else if (l_Sel != "none")
        {
            const std::filesystem::path l_Folder = (l_Root / l_Sel).lexically_normal();
            std::error_code l_Ec;
            if (!std::filesystem::is_directory(l_Folder, l_Ec))
                return -1;
            CollectPlaylistsRecursive(l_Folder, 2, l_Sources);
            if (l_Sources.empty())
                return -1;
        }

        // PlaylistCore loads playlists directly from the guild/category folders.
        // Remove copies left in the playlists folder root by older versions and save the selection.
        ClearManagedCopies();
        WriteSelectionFile(l_Sel);

        if (l_Sel == "none")
        {
            LogI("[GuildSaber/PlaylistManager] Hid GuildSaber playlists from Beat Saber");
            return 0;
        }

        LogI("[GuildSaber/PlaylistManager] Selected folder '" + l_Sel + "' (" + std::to_string(l_Sources.size()) + " playlist(s))");
        return static_cast<int>(l_Sources.size());
    }

    int PlaylistFolderManager::ResyncActive()
    {
        std::string l_Sel = NormalizeSelection(ReadSelectionFile());
        if (l_Sel != "*" && l_Sel != "none")
        {
            if (!IsValidRelativeSelection(l_Sel))
            {
                l_Sel = "*";
            }
            else
            {
                std::error_code l_Ec;
                const std::filesystem::path l_Folder = (std::filesystem::path(kPlaylistsRoot) / l_Sel).lexically_normal();
                std::vector<std::filesystem::path> l_Sources;
                if (std::filesystem::is_directory(l_Folder, l_Ec))
                    CollectPlaylistsRecursive(l_Folder, 2, l_Sources);
                if (l_Sources.empty())
                    l_Sel = "*";
            }
        }
        return ApplySelection(l_Sel);
    }

    ////////////////////////////////////////////////////////////////////////////
    // PlaylistDownloader
    ////////////////////////////////////////////////////////////////////////////

    PlaylistDownloader& PlaylistDownloader::Instance()
    {
        static PlaylistDownloader s_Instance;
        return s_Instance;
    }

    std::string PlaylistDownloader::GetGuildPlaylistsPath(const GuildExtended& p_Guild) const
    {
        return std::string(kPlaylistsRoot) + "/" + SanitizeFileName(p_Guild.info.name);
    }

    void PlaylistDownloader::FailDownload(const std::string& p_Message)
    {
        m_IsDownloading = false;
        if (OnDownloadError)
            OnDownloadError(p_Message);
    }

    void PlaylistDownloader::DownloadCoverAsync(const std::string& p_Url, const std::string& p_Directory, std::function<void()> p_Next)
    {
        HttpGetBytes(p_Url, [this, p_Url, p_Directory, p_Next](bool p_Ok, int p_Status, const std::string& p_Error, const std::vector<uint8_t>& p_Bytes) -> void {
            if (p_Status == 404)
            {
                if (p_Next) p_Next();
                return;
            }

            if (!p_Ok)
            {
                LogW("[GuildSaber/PlaylistDownloader] Failed to download cover from " + p_Url + ": HTTP "
                    + std::to_string(p_Status) + " (" + p_Error + ")");
                if (p_Next) p_Next();
                return;
            }

            UnityEngine::Texture2D* l_Texture = nullptr;
            try
            {
                l_Texture = UnityEngine::Texture2D::New_ctor(2, 2, UnityEngine::TextureFormat::RGBA32, false);
                if (!l_Texture)
                {
                    LogW("[GuildSaber/PlaylistDownloader] Failed to decode cover from " + p_Url);
                    if (p_Next) p_Next();
                    return;
                }

                auto* l_Data = ArrayFromBytes(p_Bytes.data(), p_Bytes.size());
                if (!UnityEngine::ImageConversion::LoadImage(l_Texture, l_Data, false))
                {
                    LogW("[GuildSaber/PlaylistDownloader] Failed to decode cover from " + p_Url);
                    UnityEngine::Object::Destroy(l_Texture);
                    if (p_Next) p_Next();
                    return;
                }

                auto l_Png = UnityEngine::ImageConversion::EncodeToPNG(l_Texture);
                const std::vector<uint8_t> l_PngBytes = BytesFromArray(static_cast<::Array<uint8_t>*>(l_Png));
                if (l_PngBytes.empty())
                {
                    LogW("[GuildSaber/PlaylistDownloader] Failed to encode cover from " + p_Url + " as PNG");
                    UnityEngine::Object::Destroy(l_Texture);
                    if (p_Next) p_Next();
                    return;
                }

                const std::string l_CoverPath = p_Directory + "/cover.png";
                std::ofstream l_Stream(l_CoverPath, std::ios::binary | std::ios::trunc);
                if (!l_Stream)
                    throw std::runtime_error("Cannot open " + l_CoverPath);
                l_Stream.write(reinterpret_cast<const char*>(l_PngBytes.data()), static_cast<std::streamsize>(l_PngBytes.size()));
                l_Stream.close();
                InvalidateCoverSprite(l_CoverPath);

                UnityEngine::Object::Destroy(l_Texture);
                if (p_Next) p_Next();
            }
            catch (const std::exception& l_Exception)
            {
                if (l_Texture)
                    UnityEngine::Object::Destroy(l_Texture);
                LogW("[GuildSaber/PlaylistDownloader] Failed to save cover from " + p_Url + ": " + l_Exception.what());
                if (p_Next) p_Next();
            }
        });
    }

    void PlaylistDownloader::DownloadPlaylistsAsync(int p_RangeMin, int p_RangeMax, std::optional<int> p_CategoryId)
    {
        if (m_IsDownloading)
        {
            FailDownload("Already downloading playlists");
            return;
        }

        auto l_Snapshot = GuildSaberManager::Instance().ReadySnapshot();
        if (!l_Snapshot)
        {
            FailDownload("GuildSaber is not ready to download playlists.");
            return;
        }

        m_IsDownloading = true;

        struct DownloadJob
        {
            std::shared_ptr<Snapshot>   snapshot;
            int                         rangeMin = -1;
            int                         rangeMax = INT32_MAX;
            std::optional<int>          categoryId;
            std::string                 guildPath;
            std::string                 currentCategoryPath;
            size_t                      categoryIndex = 0;
            size_t                      levelIndex = 0;
            int                         success = 0;
            int                         failed = 0;
        };
        auto l_Job = std::make_shared<DownloadJob>();
        l_Job->snapshot   = l_Snapshot;
        l_Job->rangeMin   = p_RangeMin;
        l_Job->rangeMax   = p_RangeMax;
        l_Job->categoryId = p_CategoryId;

        const GuildExtended& l_Guild = l_Snapshot->CurrentGuild();
        l_Job->guildPath = GetGuildPlaylistsPath(l_Guild);

        std::error_code l_Ec;
        std::filesystem::create_directories(l_Job->guildPath, l_Ec);
        if (l_Ec)
        {
            FailDownload(l_Ec.message());
            return;
        }

        auto l_Finish = std::make_shared<std::function<void()>>();
        *l_Finish = [this, l_Job]() -> void {
            m_IsDownloading = false;
            if (OnPlaylistsDownloadCompleted)
                OnPlaylistsDownloadCompleted(l_Job->success, l_Job->failed);
        };

        auto l_StepLevel    = std::make_shared<std::function<void()>>();
        auto l_StepCategory = std::make_shared<std::function<void()>>();

        *l_StepCategory = [this, l_Job, l_StepCategory, l_StepLevel, l_Finish]() -> void {
            const GuildExtended& l_CurGuild = l_Job->snapshot->CurrentGuild();
            while (l_Job->categoryIndex < l_CurGuild.categories.size())
            {
                const Category l_Cat = l_CurGuild.categories[l_Job->categoryIndex];
                if (l_Job->categoryId.has_value() && l_Cat.id != *l_Job->categoryId)
                {
                    l_Job->categoryIndex++;
                    continue;
                }

                l_Job->currentCategoryPath = l_Job->guildPath + "/" + SanitizeFileName(l_Cat.name);
                std::error_code l_CatEc;
                std::filesystem::create_directories(l_Job->currentCategoryPath, l_CatEc);
                if (l_CatEc)
                {
                    FailDownload(l_CatEc.message());
                    return;
                }

                l_Job->levelIndex = 0;
                DownloadCoverAsync(CategoryLogoUrl(l_Cat.id), l_Job->currentCategoryPath, [l_StepLevel, l_Finish]() -> void {
                    if (l_StepLevel && *l_StepLevel)
                        (*l_StepLevel)();
                    else if (l_Finish && *l_Finish)
                        (*l_Finish)();
                });
                return;
            }

            (*l_Finish)();
        };

        *l_StepLevel = [this, l_Job, l_StepCategory, l_StepLevel, l_Finish]() -> void {
            const GuildExtended& l_CurGuild = l_Job->snapshot->CurrentGuild();
            if (l_Job->categoryIndex >= l_CurGuild.categories.size())
            {
                (*l_Finish)();
                return;
            }

            const Category l_Cat = l_CurGuild.categories[l_Job->categoryIndex];

            while (l_Job->levelIndex < l_Job->snapshot->levelStats.size())
            {
                const MemberLevelStat l_Stat = l_Job->snapshot->levelStats[l_Job->levelIndex];
                const LevelInfo l_Level = l_Stat.level;
                const bool l_MatchesCategory = l_Level.categoryId.has_value() && *l_Level.categoryId == l_Cat.id;
                const long long l_Order = static_cast<long long>(l_Level.order);

                if (l_MatchesCategory && !(l_Order < l_Job->rangeMin || l_Order > l_Job->rangeMax))
                {
                    l_Job->levelIndex++;
                    const std::string l_LevelName = l_Level.name;

                    ApiGetPlaylist(l_Level.id, [this, l_Job, l_StepCategory, l_StepLevel, l_Cat, l_LevelName, l_Level](bool p_Ok, int, const std::string& p_Error, std::optional<PlaylistData> p_Playlist) -> void {
                        if (!p_Ok || !p_Playlist.has_value())
                        {
                            LogE("[GuildSaber/PlaylistDownloader] Failed to download playlist for " + l_LevelName + ": " + p_Error);
                            l_Job->failed++;
                            if (OnUniquePlaylistDownloadCompleted)
                                OnUniquePlaylistDownloadCompleted(l_Cat.name, l_LevelName, false);
                            (*l_StepLevel)();
                            return;
                        }

                        const GuildExtended& l_CurGuild2 = l_Job->snapshot->CurrentGuild();
                        const std::string l_FileName = GetPlaylistFileName(l_Level, l_CurGuild2);
                        const std::string l_Path = l_Job->currentCategoryPath + "/" + l_FileName;

                        try
                        {
                            std::error_code l_RemEc;
                            std::filesystem::remove(l_Path, l_RemEc);

                            const std::string l_Json = SerializePlaylist(*p_Playlist);
                            std::ofstream l_Stream(l_Path, std::ios::binary | std::ios::trunc);
                            if (!l_Stream)
                                throw std::runtime_error("Cannot open " + l_Path);
                            l_Stream.write(l_Json.data(), static_cast<std::streamsize>(l_Json.size()));
                            l_Stream.close();
                            if (!l_Stream)
                                throw std::runtime_error("Failed to write " + l_Path);
                        }
                        catch (const std::exception& l_Exception)
                        {
                            FailDownload(l_Exception.what());
                            return;
                        }

                        l_Job->success++;
                        if (OnUniquePlaylistDownloadCompleted)
                            OnUniquePlaylistDownloadCompleted(l_Cat.name, l_LevelName, true);
                        (*l_StepLevel)();
                    });
                    return;
                }

                l_Job->levelIndex++;
            }

            // Done with this category
            l_Job->categoryIndex++;
            (*l_StepCategory)();
        };

        DownloadCoverAsync(GuildLogoUrl(l_Guild.id), l_Job->guildPath, [l_StepCategory, l_Finish]() -> void {
            if (l_StepCategory && *l_StepCategory)
                (*l_StepCategory)();
            else if (l_Finish && *l_Finish)
                (*l_Finish)();
        });
    }

    ////////////////////////////////////////////////////////////////////////////
    // PlaylistDownloaderViewController
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(PlaylistDownloaderViewController);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(PlaylistDownloaderViewController)
    {
        OnViewCreation   = [this]() -> void { OnViewCreation_Impl(); };
        OnViewActivation = [this]() -> void { OnViewActivation_Impl(); };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(PlaylistDownloaderViewController)
    {
    }

    void PlaylistDownloaderViewController::OnViewCreation_Impl()
    {
        // Delete column
        m_DeleteAllButton = XUISecondaryButton::Make(u"Delete all", [this]() -> void { DeleteGuildsPlaylists(); });
        m_DeleteAllButton->Bind(&m_DeleteAllButton)->SetWidth(20.0f)->SetHeight(6.0f);

        auto l_DeleteCol = XUIVLayout::Make({ m_DeleteAllButton });
        l_DeleteCol->SetBackground(true, BlackBackground());

        // Download column
        m_GuildNameText = XUIText::Make(u"Download or update [Insert guild name] playlists:");
        m_GuildNameText->Bind(&m_GuildNameText);

        m_RangeDownloadToggle = XUIToggle::Make();
        m_RangeDownloadToggle->OnValueChanged([this](bool p_Value) -> void { RangeDownloadToggleChanged(p_Value); });
        m_RangeDownloadToggle->Bind(&m_RangeDownloadToggle);

        m_RangeDownloadMinSlider = XUISlider::Make();
        m_RangeDownloadMinSlider->OnValueChanged([this](float p_Value) -> void { RangeDownloadValueChanged(p_Value); });
        m_RangeDownloadMinSlider->SetInteger(true)->SetColor(Col(0.0f, 0.0f, 0.0f, 1.0f))->SetInteractable(false);
        m_RangeDownloadMinSlider->Bind(&m_RangeDownloadMinSlider);

        m_RangeDownloadMaxSlider = XUISlider::Make();
        m_RangeDownloadMaxSlider->OnValueChanged([this](float p_Value) -> void { RangeDownloadValueChanged(p_Value); });
        m_RangeDownloadMaxSlider->SetInteger(true)->SetColor(Col(0.0f, 0.0f, 0.0f, 1.0f))->SetInteractable(false);
        m_RangeDownloadMaxSlider->Bind(&m_RangeDownloadMaxSlider);

        m_DownloadAllButton = XUISecondaryButton::Make(u"Download all", [this]() -> void { DownloadAllClicked(); });
        m_DownloadAllButton->Bind(&m_DownloadAllButton)->SetWidth(30.0f)->SetHeight(5.0f);

        m_UniquePlaylistDownloadedText = XUIText::Make(u"");
        m_UniquePlaylistDownloadedText->Bind(&m_UniquePlaylistDownloadedText);

        auto l_DownloadCol = XUIVLayout::Make({
            m_GuildNameText,
            XUIHLayout::Make({
                XUIText::Make(u"Range download:"),
                m_RangeDownloadToggle,
            }),
            XUIHLayout::Make({
                XUIText::Make(u"Minimum level:"),
                m_RangeDownloadMinSlider,
            }),
            XUIHLayout::Make({
                XUIText::Make(u"Maximum level:"),
                m_RangeDownloadMaxSlider,
            }),
            m_DownloadAllButton,
            m_UniquePlaylistDownloadedText,
        });
        l_DownloadCol->SetBackground(true, BlackBackground());

        m_CategoriesListLayout = XUIVLayout::Make();
        m_CategoriesListLayout->SetBackground(true, BlackBackground())->Bind(&m_CategoriesListLayout);

        auto l_Row = XUIHLayout::Make({ l_DeleteCol, l_DownloadCol, m_CategoriesListLayout });
        auto l_Layout = Templates::FullRectLayoutMainView({ l_Row });
        l_Layout->SetSpacing(2.0f);
        l_Layout->OnReady([](CVLayout* x) -> void {
            x->CSizeFitter().Ptr()->set_verticalFit(UnityEngine::UI::ContentSizeFitter::FitMode::MinSize);
        });
        l_Layout->BuildUI(get_transform());

        auto& l_Downloader = PlaylistDownloader::Instance();
        l_Downloader.OnUniquePlaylistDownloadCompleted = [this](const std::string& p_Category, const std::string& p_LevelName, bool p_Success) -> void {
            UniquePlaylistsDownloadFinished(p_Category, p_LevelName, p_Success);
        };
        l_Downloader.OnPlaylistsDownloadCompleted = [this](int p_SuccessCount, int p_FailCount) -> void {
            DownloadFinished(p_SuccessCount, p_FailCount);
        };
    }

    void PlaylistDownloaderViewController::OnViewActivation_Impl()
    {
        auto l_Snapshot = GuildSaberManager::Instance().ReadySnapshot();
        if (!l_Snapshot)
            return;

        const GuildExtended& l_Guild = l_Snapshot->CurrentGuild();
        const std::string& l_GuildName = l_Guild.info.name;
        const auto& l_Levels = l_Snapshot->levelStats;
        const auto& l_Categories = l_Guild.categories;

        m_GuildNameText->SetText(U("Download or update " + l_GuildName + " playlists:"));

        bool l_HasAny = false;
        float l_MinLevel = 0.0f;
        float l_MaxLevel = 0.0f;
        for (const auto& l_Level : l_Levels)
        {
            if (l_Level.level.order == 100)
                continue;
            const float l_Order = static_cast<float>(l_Level.level.order);
            if (!l_HasAny)
            {
                l_MinLevel = l_Order;
                l_MaxLevel = l_Order;
                l_HasAny = true;
            }
            else
            {
                l_MinLevel = std::min(l_MinLevel, l_Order);
                l_MaxLevel = std::max(l_MaxLevel, l_Order);
            }
        }

        m_RangeDownloadMinSlider->SetMinValue(l_MinLevel)->SetMaxValue(l_MaxLevel)->SetValue(l_MinLevel);
        m_RangeDownloadMaxSlider->SetMinValue(l_MinLevel)->SetMaxValue(l_MaxLevel)->SetValue(l_MaxLevel);

        for (auto& l_View : m_CategoryViews)
        {
            if (l_View.root)
                l_View.root->SetActive(false);
        }

        for (size_t l_I = 0; l_I < l_Categories.size(); ++l_I)
        {
            if (l_I >= m_CategoryViews.size())
            {
                const int l_Index = static_cast<int>(m_CategoryViews.size());

                PlaylistCategoryEntry l_Entry;
                l_Entry.root = XUIHLayout::Make(u"GuildSaberCategoryView", {});
                l_Entry.root->OnReady([this, l_Index](CHLayout* x) -> void {
                    x->HOrVLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleLeft);

                    auto l_Text = XUIText::Make(u"");
                    auto l_Button = XUISecondaryButton::Make(u"Download", [this, l_Index]() -> void {
                        if (l_Index < static_cast<int>(m_CategoryViews.size()))
                        {
                            auto& l_CatEntry = m_CategoryViews[l_Index];
                            if (l_CatEntry.button)
                                l_CatEntry.button->SetInteractable(false);
                            DownloadCategoryClicked(l_CatEntry.categoryId);
                        }
                    });
                    l_Button->SetWidth(15.0f)->SetHeight(4.0f);
                    l_Button->BuildUI(x->get_transform());
                    l_Text->BuildUI(x->get_transform());

                    if (l_Index < static_cast<int>(m_CategoryViews.size()))
                    {
                        m_CategoryViews[l_Index].name   = l_Text;
                        m_CategoryViews[l_Index].button = l_Button;
                    }
                });

                m_CategoryViews.push_back(l_Entry);
                m_CategoryViews.back().root->BuildUI(m_CategoriesListLayout->Element().Ptr()->get_transform());
            }

            const auto& l_Category = l_Categories[l_I];
            m_CategoryViews[l_I].categoryId = l_Category.id;
            if (m_CategoryViews[l_I].name)
                m_CategoryViews[l_I].name->SetText(U(l_Category.name));
            if (m_CategoryViews[l_I].root)
                m_CategoryViews[l_I].root->SetActive(true);
        }
    }

    void PlaylistDownloaderViewController::DeleteGuildsPlaylists()
    {
        auto l_Snapshot = GuildSaberManager::Instance().ReadySnapshot();
        if (!l_Snapshot)
        {
            ShowMessageModal(u"GuildSaber is not ready to delete playlists");
            return;
        }

        const std::string l_GuildPath = PlaylistDownloader::Instance().GetGuildPlaylistsPath(l_Snapshot->CurrentGuild());
        std::error_code l_Ec;
        if (!std::filesystem::exists(l_GuildPath, l_Ec))
        {
            ShowMessageModal(u"Nothing to delete");
            return;
        }

        try
        {
            std::filesystem::remove_all(l_GuildPath);
        }
        catch (const std::exception& l_Exception)
        {
            ShowMessageModal(U("Failed playlists deletion:\n" + std::string(l_Exception.what())));
            return;
        }

        PlaylistFolderManager::Instance().ResyncActive();
        ShowMessageModal(u"Successfully deleted playlists", [this]() -> void { TaskFinished(); });
    }

    void PlaylistDownloaderViewController::RangeDownloadToggleChanged(bool p_Value)
    {
        m_RangeDownloadMinSlider->SetInteractable(p_Value);
        m_RangeDownloadMaxSlider->SetInteractable(p_Value);
    }

    void PlaylistDownloaderViewController::RangeDownloadValueChanged(float)
    {
        const float l_MinValue = m_RangeDownloadMinSlider->Element().Ptr()->GetValue();
        const float l_MaxValue = m_RangeDownloadMaxSlider->Element().Ptr()->GetValue();

        if (l_MinValue <= l_MaxValue + 1.401298E-45f)
            return;

        m_RangeDownloadMinSlider->SetValue(l_MaxValue, false);
        m_RangeDownloadMaxSlider->SetValue(l_MinValue, false);
    }

    void PlaylistDownloaderViewController::UniquePlaylistsDownloadFinished(const std::string& p_Category, const std::string& p_LevelName, bool p_Success)
    {
        m_UniquePlaylistDownloadedText->SetText(U(p_Success
            ? (p_Category + ": " + p_LevelName + " successfully downloaded")
            : (p_Category + ": " + p_LevelName + " failed")));
    }

    void PlaylistDownloaderViewController::DownloadFinished(int p_SuccessCount, int p_FailCount)
    {
        std::string l_Message;
        if (p_SuccessCount == 0 && p_FailCount == 0)
            l_Message = "There was nothing to download";
        else if (p_SuccessCount == 0)
            l_Message = "Failed to download " + std::to_string(p_FailCount) + (p_FailCount == 1 ? " playlist" : " playlists");
        else if (p_FailCount == 0)
            l_Message = "Successfully downloaded " + std::to_string(p_SuccessCount) + (p_SuccessCount == 1 ? " playlist" : " playlists");
        else
            l_Message = "Successfully downloaded " + std::to_string(p_SuccessCount) + (p_SuccessCount == 1 ? " playlist" : " playlists")
                + "\nFailed to download " + std::to_string(p_FailCount) + (p_FailCount == 1 ? " playlist" : " playlists");

        m_DownloadAllButton->SetInteractable(true);
        for (auto& l_View : m_CategoryViews)
        {
            if (l_View.button)
                l_View.button->SetInteractable(true);
        }
        m_DeleteAllButton->SetInteractable(true);

        PlaylistFolderManager::Instance().ResyncActive();
        ShowMessageModal(U(l_Message), [this]() -> void { TaskFinished(); });
    }

    void PlaylistDownloaderViewController::DownloadAllClicked()
    {
        if (m_RangeDownloadToggle->Element().Ptr()->GetValue())
            StartDownload(static_cast<int>(m_RangeDownloadMinSlider->Element().Ptr()->GetValue()),
                static_cast<int>(m_RangeDownloadMaxSlider->Element().Ptr()->GetValue()), std::nullopt);
        else
            StartDownload(-1, INT32_MAX, std::nullopt);
    }

    void PlaylistDownloaderViewController::DownloadCategoryClicked(int p_CategoryId)
    {
        if (m_RangeDownloadToggle->Element().Ptr()->GetValue())
            StartDownload(static_cast<int>(m_RangeDownloadMinSlider->Element().Ptr()->GetValue()),
                static_cast<int>(m_RangeDownloadMaxSlider->Element().Ptr()->GetValue()), p_CategoryId);
        else
            StartDownload(-1, INT32_MAX, p_CategoryId);
    }

    void PlaylistDownloaderViewController::StartDownload(int p_RangeMin, int p_RangeMax, std::optional<int> p_CategoryId)
    {
        SetDownloadControls(false);

        auto& l_Downloader = PlaylistDownloader::Instance();
        l_Downloader.OnDownloadError = [this](const std::string& p_Message) -> void {
            SetDownloadControls(true);
            ShowMessageModal(U("Failed to download playlists:\n" + p_Message));
        };
        l_Downloader.DownloadPlaylistsAsync(p_RangeMin, p_RangeMax, p_CategoryId);
    }

    void PlaylistDownloaderViewController::SetDownloadControls(bool p_Interactable)
    {
        m_DownloadAllButton->SetInteractable(p_Interactable);
        for (auto& l_View : m_CategoryViews)
        {
            if (l_View.button)
                l_View.button->SetInteractable(p_Interactable);
        }
        m_DeleteAllButton->SetInteractable(p_Interactable);
    }

    void PlaylistDownloaderViewController::TaskFinished()
    {
        SongCore::API::Loading::RefreshLevelPacks();
        SongCore::API::Loading::RefreshSongs();
        if (OnResultsModalClosed)
            OnResultsModalClosed();
    }

    ////////////////////////////////////////////////////////////////////////////
    // PlaylistFoldersViewController
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(PlaylistFoldersViewController);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(PlaylistFoldersViewController)
    {
        OnViewCreation   = [this]() -> void { OnViewCreation_Impl(); };
        OnViewActivation = [this]() -> void { OnViewActivation_Impl(); };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(PlaylistFoldersViewController)
    {
    }

    void PlaylistFoldersViewController::OnViewCreation_Impl()
    {
        Resources::Instance().EnsureLoaded();

        m_BackButton = XUISecondaryButton::Make(u"Back", [this]() -> void { GoBack(); });
        m_BackButton->SetWidth(14.0f)->SetHeight(6.0f);
        m_BackButton->OnReady([](CSecondaryButton* x) -> void { ApplySecondaryButtonStyle(x, 14.0f, 6.0f); });

        m_TitleText = XUIText::Make(u"GuildSaber folders");
        m_TitleText->SetFontSize(5.0f)->SetStyle(FontStyles::Bold)->SetAlign(TextAlignmentOptions::MidlineLeft)->SetWrapping(false);
        m_TitleText->OnReady([](CText* x) -> void {
            x->LElement().Ptr()->set_preferredWidth(98.0f);
            x->LElement().Ptr()->set_preferredHeight(7.0f);
            x->LElement().Ptr()->set_flexibleWidth(0.0f);
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
        });

        auto l_OpenDownloaderButton = XUISecondaryButton::Make(u"Downloader", [this]() -> void {
            if (OnOpenDownloader)
                OnOpenDownloader();
        });
        l_OpenDownloaderButton->SetWidth(26.0f)->SetHeight(6.0f);
        l_OpenDownloaderButton->OnReady([](CSecondaryButton* x) -> void { ApplySecondaryButtonStyle(x, 26.0f, 6.0f); });

        auto l_HeaderRow = XUIHLayout::Make({ m_BackButton, m_TitleText, l_OpenDownloaderButton });
        l_HeaderRow->SetWidth(146.0f)->SetHeight(8.0f)->SetPadding(0)->SetSpacing(1.5f);
        l_HeaderRow->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleLeft);
        });

        m_ActionButton = XUISecondaryButton::Make(u"Show all playlists", [this]() -> void {
            if (m_Page == EPage::Guild && !m_GuildName.empty())
                ActivateSelection(m_GuildName);
            else if (m_Page == EPage::Category && !m_GuildName.empty() && !m_CategoryName.empty())
                ActivateSelection(m_GuildName + "/" + m_CategoryName);
            else
                ActivateSelection("*");
        });
        m_ActionButton->SetWidth(38.0f)->SetHeight(6.0f);
        m_ActionButton->OnReady([](CSecondaryButton* x) -> void { ApplySecondaryButtonStyle(x, 38.0f, 6.0f); });

        m_HideButton = XUISecondaryButton::Make(u"Hide from Beat Saber", [this]() -> void { HideFromBeatSaber(); });
        m_HideButton->SetWidth(33.0f)->SetHeight(6.0f);
        m_HideButton->OnReady([](CSecondaryButton* x) -> void { ApplySecondaryButtonStyle(x, 33.0f, 6.0f); });

        auto l_RefreshButton = XUISecondaryButton::Make(u"Refresh", [this]() -> void { Refresh(); });
        l_RefreshButton->SetWidth(18.0f)->SetHeight(6.0f);
        l_RefreshButton->OnReady([](CSecondaryButton* x) -> void { ApplySecondaryButtonStyle(x, 18.0f, 6.0f); });

        auto l_ActionRow = XUIHLayout::Make({ m_ActionButton, m_HideButton, l_RefreshButton });
        l_ActionRow->SetWidth(146.0f)->SetHeight(7.0f)->SetPadding(0)->SetSpacing(1.5f);
        l_ActionRow->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleLeft);
        });

        m_StatusText = XUIText::Make(u"In Beat Saber: All GuildSaber playlists");
        m_StatusText->SetFontSize(3.6f)->SetAlign(TextAlignmentOptions::MidlineLeft)->SetWrapping(false)->SetAlpha(0.85f);
        m_StatusText->OnReady([](CText* x) -> void {
            x->LElement().Ptr()->set_preferredWidth(140.0f);
            x->LElement().Ptr()->set_preferredHeight(5.0f);
            x->LElement().Ptr()->set_flexibleWidth(0.0f);
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
        });

        auto l_StatusRow = XUIHLayout::Make({ m_StatusText });
        l_StatusRow->SetWidth(146.0f)->SetHeight(5.0f)->SetPadding(0)->SetSpacing(0);
        l_StatusRow->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleLeft);
        });

        m_Scroll = XUIVScrollView::Make();
        auto l_ScrollRow = XUIHLayout::Make({ m_Scroll });
        l_ScrollRow->SetWidth(146.0f)->SetHeight(53.0f)->SetSpacing(0)->SetPadding(0)->SetBackground(true, WithAlpha(Col(0.0f, 0.0f, 0.0f, 1.0f), 0.55f));
        l_ScrollRow->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->CSizeFitter().Ptr()->set_horizontalFit(UnityEngine::UI::ContentSizeFitter::FitMode::Unconstrained);
            x->CSizeFitter().Ptr()->set_verticalFit(UnityEngine::UI::ContentSizeFitter::FitMode::Unconstrained);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(true);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(true);
        });

        auto l_Root = Templates::FullRectLayoutMainView({ l_HeaderRow, l_ActionRow, l_StatusRow, l_ScrollRow });
        l_Root->SetSpacing(1.0f)->SetPadding(2);
        l_Root->OnReady([this](CVLayout*) -> void {
            m_Ready = true;
            Refresh();
        });
        l_Root->BuildUI(get_transform());
    }

    void PlaylistFoldersViewController::OnViewActivation_Impl()
    {
        m_Page = EPage::Root;
        m_GuildName.clear();
        m_GuildPath.clear();
        m_CategoryName.clear();
        m_CategoryPath.clear();
        if (m_Ready)
            Refresh();
    }

    void PlaylistFoldersViewController::ClearRows()
    {
        for (auto& l_Row : m_RowObjects)
        {
            if (auto* l_GO = l_Row.Ptr())
            {
                l_GO->SetActive(false);
                UnityEngine::Object::Destroy(l_GO);
            }
        }
        m_RowObjects.clear();
    }

    void PlaylistFoldersViewController::RefreshHeader()
    {
        if (!m_BackButton)
            return;

        m_BackButton->SetActive(m_Page != EPage::Root);
        if (m_TitleText)
        {
            if (m_Page == EPage::Root)
                m_TitleText->SetText(u"GuildSaber folders");
            else if (m_Page == EPage::Guild)
                m_TitleText->SetText(U(Truncate(m_GuildName, 26)));
            else
                m_TitleText->SetText(U(Truncate(m_CategoryName, 28)));
        }
        if (m_ActionButton)
        {
            if (m_Page == EPage::Root)
                m_ActionButton->SetText(u"Show all playlists");
            else if (m_Page == EPage::Guild)
                m_ActionButton->SetText(u"Show this guild");
            else
                m_ActionButton->SetText(u"Show this folder");
        }
        if (m_StatusText)
        {
            const std::string l_Label = PlaylistFolderManager::GetSelectionLabel(PlaylistFolderManager::Instance().GetSelection());
            m_StatusText->SetText(U("In Beat Saber: " + l_Label));
        }
    }

    void PlaylistFoldersViewController::Refresh()
    {
        if (!m_Ready || !m_Scroll || !m_Scroll->Element().Ptr())
            return;

        ClearRows();
        RefreshHeader();

        auto& l_Manager = PlaylistFolderManager::Instance();
        if (m_Page == EPage::Root)
        {
            const auto l_Folders = l_Manager.ListGuildFolders();
            if (l_Folders.empty())
                AddEmptyRow("No playlist folders yet. Use Downloader to download a guild.");
            else
                BuildFolderGrid(l_Folders, true);
        }
        else if (m_Page == EPage::Guild)
        {
            const auto l_Folders = l_Manager.ListCategoryFolders(m_GuildPath);
            if (l_Folders.empty())
                AddEmptyRow("This guild folder has no category playlists yet.");
            else
                BuildFolderGrid(l_Folders, false);
        }
        else
        {
            const auto l_Playlists = l_Manager.ListPlaylists(m_CategoryPath);
            if (l_Playlists.empty())
                AddEmptyRow("This folder has no playlists.");
            else
            {
                for (const auto& l_Playlist : l_Playlists)
                    AddPlaylistRow(l_Playlist);
            }
        }

        m_Scroll->Element().Ptr()->UpdateContentSize();
        m_Scroll->Element().Ptr()->ScrollTo(0.0f, false);
    }

    void PlaylistFoldersViewController::BuildFolderGrid(const std::vector<PlaylistFolderEntry>& p_Entries, bool p_IsGuildLevel)
    {
        const size_t l_Columns = 4;
        for (size_t l_I = 0; l_I < p_Entries.size(); l_I += l_Columns)
        {
            std::vector<std::shared_ptr<IXUIElement>> l_Tiles;
            for (size_t l_C = 0; l_C < l_Columns && l_I + l_C < p_Entries.size(); ++l_C)
            {
                const PlaylistFolderEntry l_Entry = p_Entries[l_I + l_C];
                l_Tiles.push_back(MakeFolderTile(l_Entry, [this, l_Entry, p_IsGuildLevel]() -> void {
                    if (p_IsGuildLevel)
                        OpenGuild(l_Entry);
                    else
                        OpenCategory(l_Entry);
                }));
            }

            auto l_Row = XUIHLayout::Make(l_Tiles);
            l_Row->SetWidth(144.0f)->SetHeight(26.0f)->SetSpacing(1.5f)->SetPadding(0);
            l_Row->OnReady([](CHLayout* x) -> void {
                x->LElement().Ptr()->set_flexibleHeight(0.0f);
                x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
                x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                x->HOrVLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleLeft);
            });
            l_Row->BuildUI(m_Scroll->Element().Ptr()->Container().Ptr());
            if (auto* l_RT = l_Row->RTransform().Ptr())
            {
                auto l_GO = l_RT->get_gameObject();
                if (l_GO)
                    m_RowObjects.push_back(l_GO.unsafePtr());
            }
        }
    }

    void PlaylistFoldersViewController::AddEmptyRow(const std::string& p_Message)
    {
        auto l_Text = XUIText::Make(U(Truncate(p_Message, 54)));
        l_Text->SetFontSize(3.6f)->SetAlign(TextAlignmentOptions::Center)->SetWrapping(false)->SetAlpha(0.85f);
        l_Text->OnReady([](CText* x) -> void {
            x->LElement().Ptr()->set_preferredWidth(136.0f);
            x->LElement().Ptr()->set_preferredHeight(5.5f);
            x->LElement().Ptr()->set_flexibleWidth(0.0f);
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
        });

        auto l_Row = XUIHLayout::Make({ l_Text });
        l_Row->SetWidth(140.0f)->SetHeight(12.0f)->SetPadding(0)->SetSpacing(0);
        l_Row->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleCenter);
        });
        l_Row->BuildUI(m_Scroll->Element().Ptr()->Container().Ptr());
        if (auto* l_RT = l_Row->RTransform().Ptr())
        {
            auto l_GO = l_RT->get_gameObject();
            if (l_GO)
                m_RowObjects.push_back(l_GO.unsafePtr());
        }
    }

    void PlaylistFoldersViewController::AddPlaylistRow(const PlaylistFileEntry& p_Entry)
    {
        std::string l_Label = p_Entry.title.empty() ? p_Entry.fileName : p_Entry.title;
        if (p_Entry.songCount > 0)
            l_Label += "  (" + std::to_string(p_Entry.songCount) + ")";
        l_Label = Truncate(l_Label, 48);

        auto l_Text = XUIText::Make(U(l_Label));
        l_Text->SetFontSize(3.6f)->SetAlign(TextAlignmentOptions::MidlineLeft)->SetWrapping(false);
        l_Text->OnReady([](CText* x) -> void {
            x->LElement().Ptr()->set_preferredWidth(136.0f);
            x->LElement().Ptr()->set_preferredHeight(5.5f);
            x->LElement().Ptr()->set_flexibleWidth(0.0f);
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
        });

        auto l_Row = XUIHLayout::Make({ l_Text });
        l_Row->SetWidth(140.0f)->SetHeight(6.5f)->SetPadding(0)->SetSpacing(0);
        l_Row->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleLeft);
        });
        l_Row->BuildUI(m_Scroll->Element().Ptr()->Container().Ptr());
        if (auto* l_RT = l_Row->RTransform().Ptr())
        {
            auto l_GO = l_RT->get_gameObject();
            if (l_GO)
                m_RowObjects.push_back(l_GO.unsafePtr());
        }
    }

    void PlaylistFoldersViewController::OpenGuild(const PlaylistFolderEntry& p_Entry)
    {
        m_Page = EPage::Guild;
        m_GuildName = p_Entry.name;
        m_GuildPath = p_Entry.path;
        m_CategoryName.clear();
        m_CategoryPath.clear();
        Refresh();
    }

    void PlaylistFoldersViewController::OpenCategory(const PlaylistFolderEntry& p_Entry)
    {
        m_Page = EPage::Category;
        m_CategoryName = p_Entry.name;
        m_CategoryPath = p_Entry.path;
        Refresh();
    }

    void PlaylistFoldersViewController::GoBack()
    {
        if (m_Page == EPage::Category)
        {
            m_Page = EPage::Guild;
            m_CategoryName.clear();
            m_CategoryPath.clear();
            Refresh();
        }
        else if (m_Page == EPage::Guild)
        {
            m_Page = EPage::Root;
            m_GuildName.clear();
            m_GuildPath.clear();
            m_CategoryName.clear();
            m_CategoryPath.clear();
            Refresh();
        }
    }

    void PlaylistFoldersViewController::ActivateSelection(const std::string& p_Selection)
    {
        auto& l_Manager = PlaylistFolderManager::Instance();
        const int l_Count = l_Manager.ApplySelection(p_Selection);
        if (l_Count < 0)
        {
            ShowMessageModal(u"No playlists found in this folder.\nDownload them with the Downloader first.");
            return;
        }
        if (l_Count == 0)
        {
            ShowMessageModal(u"No GuildSaber playlists are downloaded yet.\nUse the Downloader first.", [this]() -> void { Refresh(); });
            return;
        }

        const std::string l_Label = PlaylistFolderManager::GetSelectionLabel(p_Selection);
        std::string l_Message = "Selected folder: " + l_Label + "\n"
            + std::to_string(l_Count) + (l_Count == 1 ? " playlist is" : " playlists are") + " now visible in Beat Saber.\n"
            + "Close this menu and check Solo > Custom Levels.";
        ShowMessageModal(U(l_Message), [this]() -> void {
            RefreshSongLists();
            Refresh();
        });
    }

    void PlaylistFoldersViewController::HideFromBeatSaber()
    {
        PlaylistFolderManager::Instance().ApplySelection("none");
        ShowMessageModal(u"GuildSaber playlists are hidden from Beat Saber.\nClose this menu and check Solo > Custom Levels.", [this]() -> void {
            RefreshSongLists();
            Refresh();
        });
    }

    void PlaylistFoldersViewController::RefreshSongLists()
    {
        TryGuarded("PlaylistFolders.RefreshSongs", []() -> void {
            SongCore::API::Loading::RefreshLevelPacks();
            SongCore::API::Loading::RefreshSongs();
        });
    }

    ////////////////////////////////////////////////////////////////////////////
    // PlaylistDownloaderFlowCoordinator
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(PlaylistDownloaderFlowCoordinator);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(PlaylistDownloaderFlowCoordinator)
    {
        Title = [this]() -> std::u16string_view { return u"Guild Saber playlists"; };
        GetInitialViewsController = [this]() -> t_Views {
            EnsureViews();
            return { m_View ? m_View.Ptr(false) : nullptr, nullptr, nullptr };
        };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(PlaylistDownloaderFlowCoordinator)
    {
    }

    PlaylistDownloaderFlowCoordinator* PlaylistDownloaderFlowCoordinator::Instance()
    {
        static CP_SDK::Utils::MonoPtr<PlaylistDownloaderFlowCoordinator> s_Instance;
        if (!s_Instance)
            s_Instance = CP_SDK_BS::UI::HMUIUIUtils::CreateFlowCoordinator<PlaylistDownloaderFlowCoordinator*>();
        return s_Instance.Ptr();
    }

    void PlaylistDownloaderFlowCoordinator::EnsureViews()
    {
        if (!m_View)
        {
            m_View = CreateViewController<PlaylistDownloaderViewController*>();
            if (m_View)
            {
                m_View->OnResultsModalClosed = [this]() -> void { Dismiss(); };
                m_View->OnOpenFolders = [this]() -> void { ShowFoldersView(); };
            }
        }
        if (!m_FoldersView)
        {
            m_FoldersView = CreateViewController<PlaylistFoldersViewController*>();
            if (m_FoldersView)
                m_FoldersView->OnOpenDownloader = [this]() -> void { ShowDownloaderView(); };
        }
    }

    void PlaylistDownloaderFlowCoordinator::Show()
    {
        EnsureViews();
        Present(false);
    }

    void PlaylistDownloaderFlowCoordinator::ShowFoldersView()
    {
        EnsureViews();
        if (!m_FoldersView)
            return;
        ChangeView(m_FoldersView.Ptr(false), nullptr, nullptr);
    }

    void PlaylistDownloaderFlowCoordinator::ShowDownloaderView()
    {
        EnsureViews();
        if (!m_View)
            return;
        ChangeView(m_View.Ptr(false), nullptr, nullptr);
    }

}
