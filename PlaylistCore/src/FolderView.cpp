#include "FolderView.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "Main.hpp"
#include "PlaylistCore.hpp"
#include "SpriteCache.hpp"
#include "assets.hpp"
#include "System/Collections/Generic/IReadOnlyCollection_1.hpp"
#include "System/Collections/Generic/IReadOnlyList_1.hpp"
#include "System/IO/File.hpp"
#include "UnityEngine/ImageConversion.hpp"
#include "UnityEngine/Rect.hpp"
#include "UnityEngine/Sprite.hpp"
#include "UnityEngine/SpriteMeshType.hpp"
#include "UnityEngine/Texture2D.hpp"
#include "UnityEngine/TextureFormat.hpp"
#include "UnityEngine/Vector2.hpp"
#include "UnityEngine/Vector4.hpp"
#include "Utils.hpp"
#include "beatsaber-hook/shared/utils/il2cpp-utils.hpp"
#include "bsml/shared/BSML-Lite/Creation/Image.hpp"
#include "songcore/shared/SongLoader/CustomLevelPack.hpp"

using namespace GlobalNamespace;
using namespace PlaylistCore;
using namespace SongCore::SongLoader;

namespace PlaylistCore::FolderView {
    namespace {
        static constexpr char const* FolderPrefix = "custom_levelPack_PlaylistCoreFolder_";
        static constexpr char const* GuildPrefix = "custom_levelPack_PlaylistCoreFolder_Guild/";
        static constexpr char const* CategoryPrefix = "custom_levelPack_PlaylistCoreFolder_Category/";
        static constexpr char const* BackID = "custom_levelPack_PlaylistCoreFolder_Back";

        enum class Mode { Root, Guild, Category };

        struct CategoryFolder {
            std::string name;
            std::filesystem::path path;
            std::filesystem::path coverPath;
        };

        struct GuildFolder {
            std::string name;
            std::filesystem::path path;
            std::filesystem::path coverPath;
            std::vector<CategoryFolder> categories;
        };

        Mode mode = Mode::Root;
        std::string currentGuild;
        std::string currentCategory;
        // Non GuildSaber entries from the game's custom songs list (Custom Levels, normal playlists, etc.)
        std::vector<BeatmapLevelPack*> basePacks;
        std::unordered_map<std::string, UnityEngine::Sprite*> folderCovers;

        std::string ToLower(std::string value) {
            std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return (char) std::tolower(c); });
            return value;
        }

        bool IsHiddenName(std::string const& name) {
            return name.empty() || name[0] == '.';
        }

        // GuildSaber playlist file names start with the zero-padded level order (e.g. "001_...")
        int GetLevelOrderFromFileName(std::filesystem::path const& path) {
            auto name = path.filename().string();
            if (name.empty() || !std::isdigit((unsigned char) name[0]))
                return -1;
            int value = 0;
            for (char c : name) {
                if (!std::isdigit((unsigned char) c))
                    break;
                if (value > 100000000)
                    return -1;
                value = value * 10 + (c - '0');
            }
            return value;
        }

        bool IsPlaylistFile(std::filesystem::path const& path) {
            auto ext = ToLower(path.extension().string());
            return ext == ".bplist" || ext == ".json" || ext == ".blist";
        }

        bool DirectoryHasPlaylistFile(std::filesystem::path const& dir) {
            std::error_code ec;
            std::filesystem::recursive_directory_iterator it(dir, std::filesystem::directory_options::skip_permission_denied, ec), end;
            if (ec)
                return false;
            while (it != end) {
                std::error_code entryEc;
                if (it->is_regular_file(entryEc) && IsPlaylistFile(it->path()))
                    return true;
                it.increment(ec);
                if (ec)
                    break;
            }
            return false;
        }

        std::vector<GuildFolder> ScanGuildFolders() {
            std::vector<GuildFolder> guilds;
            std::filesystem::path root(GetPlaylistsPath());
            std::error_code ec;
            std::filesystem::directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end;
            if (ec)
                return guilds;
            while (it != end) {
                std::error_code entryEc;
                if (it->is_directory(entryEc)) {
                    auto guildPath = it->path();
                    auto guildName = guildPath.filename().string();
                    if (!IsHiddenName(guildName)) {
                        GuildFolder guild;
                        guild.name = guildName;
                        guild.path = guildPath;
                        guild.coverPath = guildPath / "cover.png";

                        std::error_code catEc;
                        std::filesystem::directory_iterator catIt(guildPath, std::filesystem::directory_options::skip_permission_denied, catEc), catEnd;
                        if (!catEc) {
                            while (catIt != catEnd) {
                                std::error_code catTypeEc;
                                if (catIt->is_directory(catTypeEc)) {
                                    auto catPath = catIt->path();
                                    auto catName = catPath.filename().string();
                                    if (!IsHiddenName(catName)) {
                                        auto coverPath = catPath / "cover.png";
                                        bool hasCover = std::filesystem::is_regular_file(coverPath);
                                        if (hasCover || DirectoryHasPlaylistFile(catPath)) {
                                            CategoryFolder category;
                                            category.name = catName;
                                            category.path = catPath;
                                            category.coverPath = coverPath;
                                            guild.categories.push_back(std::move(category));
                                        }
                                    }
                                }
                                catIt.increment(catEc);
                                if (catEc)
                                    break;
                            }
                        }
                        std::sort(guild.categories.begin(), guild.categories.end(), [](CategoryFolder const& a, CategoryFolder const& b) {
                            return ToLower(a.name) < ToLower(b.name);
                        });
                        if (!guild.categories.empty() || std::filesystem::is_regular_file(guild.coverPath))
                            guilds.push_back(std::move(guild));
                    }
                }
                it.increment(ec);
                if (ec)
                    break;
            }
            std::sort(guilds.begin(), guilds.end(), [](GuildFolder const& a, GuildFolder const& b) {
                return ToLower(a.name) < ToLower(b.name);
            });
            return guilds;
        }

        bool GetPlaylistLocation(Playlist* playlist, std::string& guild, std::string& category) {
            if (!playlist || playlist->path.empty())
                return false;
            auto root = std::filesystem::path(GetPlaylistsPath());
            auto rel = std::filesystem::path(playlist->path).lexically_relative(root);
            auto first = rel.begin();
            if (first == rel.end() || first->string() == ".." || rel.is_absolute())
                return false;
            std::vector<std::string> parts;
            for (auto const& part : rel) {
                auto s = part.string();
                if (s.empty() || s == ".")
                    continue;
                if (s == "..")
                    return false;
                parts.push_back(s);
            }
            if (parts.size() < 3)
                return false;
            guild = parts[0];
            category = parts[1];
            return true;
        }

        bool IsGuildSaberPlaylist(Playlist* playlist) {
            std::string guild, category;
            return GetPlaylistLocation(playlist, guild, category);
        }

        UnityEngine::Sprite* GetFolderCoverSprite(std::filesystem::path const& coverPath) {
            auto path = coverPath.string();
            auto found = folderCovers.find(path);
            if (found != folderCovers.end())
                return found->second;
            if (!std::filesystem::is_regular_file(coverPath)) {
                folderCovers[path] = nullptr;
                return nullptr;
            }
            try {
                auto bytes = System::IO::File::ReadAllBytes(path);
                auto texture = UnityEngine::Texture2D::New_ctor(0, 0, UnityEngine::TextureFormat::RGBA32, false, false);
                UnityEngine::ImageConversion::LoadImage(texture, bytes);
                PlaylistCore::Utils::ProcessImage(texture, false);
                auto sprite = UnityEngine::Sprite::Create(
                    texture,
                    UnityEngine::Rect(0, 0, texture->get_width(), texture->get_height()),
                    {0.5f, 0.5f},
                    1024,
                    1,
                    UnityEngine::SpriteMeshType::FullRect,
                    {0, 0, 0, 0},
                    false
                );
                CacheSprite(sprite, "foldercover:" + path);
                folderCovers[path] = sprite;
                return sprite;
            } catch (std::exception const& exc) {
                LOG_ERROR("Error loading folder cover {}: {}", path, exc.what());
                folderCovers[path] = nullptr;
                return nullptr;
            }
        }

        BeatmapLevelPack* MakeFolderPack(std::string const& id, std::string const& name, std::filesystem::path const& coverPath = {}) {
            UnityEngine::Sprite* cover = nullptr;
            if (!coverPath.empty())
                cover = GetFolderCoverSprite(coverPath);
            if (!cover)
                cover = GetDefaultCoverImage();
            return CustomLevelPack::New(id, name, cover);
        }

        BeatmapLevelPack* MakeGuildPack(GuildFolder const& guild) {
            return MakeFolderPack(std::string(GuildPrefix) + guild.name, guild.name, guild.coverPath);
        }

        BeatmapLevelPack* MakeCategoryPack(std::string const& guild, CategoryFolder const& category) {
            return MakeFolderPack(std::string(CategoryPrefix) + guild + "/" + category.name, category.name, category.coverPath);
        }

        // Builds one cover image from the covers of all categories in a guild.
        UnityEngine::Sprite* GetMergedCategoryCoverSprite(GuildFolder const& guild) {
            auto cacheKey = "allcover:" + guild.name;
            auto found = folderCovers.find(cacheKey);
            if (found != folderCovers.end())
                return found->second;

            std::vector<UnityEngine::Texture2D*> textures;
            for (auto const& category : guild.categories) {
                if (!std::filesystem::is_regular_file(category.coverPath))
                    continue;
                try {
                    auto bytes = System::IO::File::ReadAllBytes(category.coverPath.string());
                    auto texture = UnityEngine::Texture2D::New_ctor(0, 0, UnityEngine::TextureFormat::RGBA32, false, false);
                    if (!UnityEngine::ImageConversion::LoadImage(texture, bytes)) {
                        UnityEngine::Object::Destroy(texture);
                        continue;
                    }
                    textures.push_back(texture);
                } catch (std::exception const& exc) {
                    LOG_ERROR("Error loading category cover {}: {}", category.coverPath.string(), exc.what());
                }
            }
            if (textures.empty()) {
                folderCovers[cacheKey] = nullptr;
                return nullptr;
            }

            constexpr int size = 256;
            const int count = (int) textures.size();

            auto merged = UnityEngine::Texture2D::New_ctor(size, size, UnityEngine::TextureFormat::RGBA32, false, false);
            ArrayW<UnityEngine::Color> pixels(size * size);
            for (int i = 0; i < size * size; i++)
                pixels[i] = UnityEngine::Color(0.0f, 0.0f, 0.0f, 1.0f);

            struct SourceTexture {
                UnityEngine::Texture2D* texture;
                int width;
                int height;
                ArrayW<UnityEngine::Color> pixels;
            };
            std::vector<SourceTexture> sources;
            for (auto* texture : textures) {
                const int w = texture->get_width();
                const int h = texture->get_height();
                if (w <= 0 || h <= 0)
                    continue;
                sources.push_back({ texture, w, h, texture->GetPixels() });
            }
            if (sources.empty()) {
                UnityEngine::Object::Destroy(merged);
                for (auto* texture : textures)
                    UnityEngine::Object::Destroy(texture);
                folderCovers[cacheKey] = nullptr;
                return nullptr;
            }

            // Cut the category covers into equal pie slices around the center.
            const double sliceSize = 2.0 * 3.14159265358979323846 / (double) sources.size();
            const double pi = 3.14159265358979323846;
            for (int y = 0; y < size; y++) {
                for (int x = 0; x < size; x++) {
                    const double dx = ((double) x + 0.5) / size * 2.0 - 1.0;
                    const double dy = ((double) y + 0.5) / size * 2.0 - 1.0;
                    double angle = std::atan2(dy, dx) + pi;
                    int slice = (int) (angle / sliceSize);
                    if (slice >= (int) sources.size())
                        slice = (int) sources.size() - 1;
                    if (slice < 0)
                        slice = 0;
                    auto const& source = sources[slice];
                    int sx = (int) ((double) x * source.width / size);
                    int sy = (int) ((double) y * source.height / size);
                    if (sx >= source.width)
                        sx = source.width - 1;
                    if (sy >= source.height)
                        sy = source.height - 1;
                    pixels[y * size + x] = source.pixels[sy * source.width + sx];
                }
            }

            merged->SetPixels(pixels);
            merged->Apply();
            for (auto* texture : textures)
                UnityEngine::Object::Destroy(texture);

            auto sprite = UnityEngine::Sprite::Create(
                merged,
                UnityEngine::Rect(0, 0, size, size),
                {0.5f, 0.5f},
                1024,
                1,
                UnityEngine::SpriteMeshType::FullRect,
                {0, 0, 0, 0},
                false
            );
            CacheSprite(sprite, cacheKey);
            folderCovers[cacheKey] = sprite;
            return sprite;
        }

        BeatmapLevelPack* MakeAllCategoryPack(GuildFolder const& guild) {
            UnityEngine::Sprite* cover = GetMergedCategoryCoverSprite(guild);
            if (!cover)
                cover = GetDefaultCoverImage();
            return CustomLevelPack::New(std::string(CategoryPrefix) + guild.name + "/All", "All", cover);
        }

        // Builds one playlist for a level by combining the songs of every category playlist with that level number.
        // It is created fresh every time because these packs are not added to the game's pack repository and can be garbage collected.
        CustomLevelPack* GetMergedLevelPack(std::string const& guild, int levelOrder, std::vector<Playlist*> const& playlists) {
            if (playlists.empty() || !playlists.front() || !playlists.front()->playlistCS)
                return nullptr;

            std::vector<BeatmapLevel*> levels;
            std::unordered_set<BeatmapLevel*> seen;
            for (auto* playlist : playlists) {
                if (!playlist || !playlist->playlistCS)
                    continue;
                ArrayW<BeatmapLevel*> playlistLevels(playlist->playlistCS->_beatmapLevels);
                if (!playlistLevels)
                    continue;
                for (auto* level : playlistLevels) {
                    if (!level)
                        continue;
                    if (seen.insert(level).second)
                        levels.push_back(level);
                }
            }

            // Replace the category name in the playlist name with "All" since it combines every category.
            std::string name = playlists.front()->name;
            std::string guildName, categoryName;
            if (GetPlaylistLocation(playlists.front(), guildName, categoryName) && !categoryName.empty()) {
                auto pos = name.find(categoryName);
                if (pos != std::string::npos)
                    name.replace(pos, categoryName.size(), "All");
                else if (name != "All")
                    name = "All - " + name;
            }
            UnityEngine::Sprite* cover = playlists.front()->playlistCS->coverImage;
            if (!cover)
                cover = GetDefaultCoverImage();
            auto* pack = CustomLevelPack::New(
                "custom_levelPack_PlaylistCoreMerged_" + guild + "/" + std::to_string(levelOrder),
                name,
                cover
            );
            if (!pack)
                return nullptr;
            pack->SetLevels(levels);
            return pack;
        }

        UnityEngine::Sprite* GetBackIconSprite() {
            if (auto cached = HasCachedSprite("backicon"))
                return cached;
            auto sprite = BSML::Lite::ArrayToSprite(IncludedAssets::BackArrow_png);
            if (!sprite)
                return GetDefaultCoverImage();
            CacheSprite(sprite, "backicon");
            return sprite;
        }

        BeatmapLevelPack* MakeBackPack() {
            return CustomLevelPack::New(BackID, "Back", GetBackIconSprite());
        }

        bool ReadPackList(
            System::Collections::Generic::IReadOnlyList_1<BeatmapLevelPack*>* input,
            std::vector<BeatmapLevelPack*>& out
        ) {
            out.clear();
            if (!input)
                return false;
            int32_t count = 0;
            auto* collection = reinterpret_cast<System::Collections::Generic::IReadOnlyCollection_1<BeatmapLevelPack*>*>(input);
            try {
                count = collection->get_Count();
                if (count < 0)
                    return false;
                out.reserve((size_t) count);
                for (int32_t i = 0; i < count; i++) {
                    auto* pack = input->get_Item(i);
                    if (pack)
                        out.push_back(pack);
                }
            } catch (std::exception const& exc) {
                LOG_ERROR("Failed to read playlist pack list: {}", exc.what());
                out.clear();
                return false;
            }
            return true;
        }
    }

    bool IsFolderPack(BeatmapLevelPack* pack) {
        if (!pack)
            return false;
        std::string id = (std::string) pack->packID;
        return id.starts_with(FolderPrefix);
    }

    bool BuildCurrentList(std::vector<BeatmapLevelPack*>& out, int& outSelectedIndex) {
        out.clear();
        outSelectedIndex = 0;
        auto guilds = ScanGuildFolders();

        if (mode == Mode::Category) {
            bool validGuild = false, validCategory = false;
            for (auto const& guild : guilds) {
                if (guild.name != currentGuild)
                    continue;
                validGuild = true;
                if (currentCategory == "All")
                    validCategory = true;
                for (auto const& category : guild.categories) {
                    if (category.name == currentCategory) {
                        validCategory = true;
                        break;
                    }
                }
                break;
            }
            if (!validCategory) {
                currentCategory.clear();
                mode = validGuild ? Mode::Guild : Mode::Root;
            }
        }

        if (mode == Mode::Guild) {
            GuildFolder const* foundGuild = nullptr;
            for (auto const& guild : guilds) {
                if (guild.name == currentGuild) {
                    foundGuild = &guild;
                    break;
                }
            }
            if (!foundGuild) {
                currentGuild.clear();
                currentCategory.clear();
                mode = Mode::Root;
            } else {
                // Back is always the first cell at the top of the list.
                out.push_back(MakeBackPack());
                if (!foundGuild->categories.empty())
                    out.push_back(MakeAllCategoryPack(*foundGuild));
                for (auto const& category : foundGuild->categories)
                    out.push_back(MakeCategoryPack(currentGuild, category));
                // Highlight the first category when one exists, but folder cells always respond to clicks.
                outSelectedIndex = out.size() > 1 ? 1 : 0;
                return true;
            }
        }

        if (mode == Mode::Category) {
            // Back comes first and is selected so no playlist is auto-selected and every playlist is unselected.
            out.push_back(MakeBackPack());
            std::vector<Playlist*> categoryPlaylists;
            for (auto* playlist : GetLoadedPlaylists()) {
                if (!playlist || !playlist->playlistCS)
                    continue;
                if (!IsPlaylistShown(playlist->path))
                    continue;
                std::string guild, category;
                if (!GetPlaylistLocation(playlist, guild, category))
                    continue;
                if (guild != currentGuild)
                    continue;
                if (currentCategory != "All" && category != currentCategory)
                    continue;
                categoryPlaylists.push_back(playlist);
            }
            // Order GuildSaber playlists numerically by level instead of by playlist order config.
            std::sort(categoryPlaylists.begin(), categoryPlaylists.end(), [](Playlist* a, Playlist* b) {
                auto aOrder = GetLevelOrderFromFileName(a->path);
                auto bOrder = GetLevelOrderFromFileName(b->path);
                if (aOrder != bOrder) {
                    if (aOrder < 0)
                        return false;
                    if (bOrder < 0)
                        return true;
                    return aOrder < bOrder;
                }
                return ToLower(std::filesystem::path(a->path).filename().string()) < ToLower(std::filesystem::path(b->path).filename().string());
            });
            if (currentCategory == "All") {
                // Merge the category playlists of each level into one playlist.
                std::map<int, std::vector<Playlist*>> byLevel;
                std::vector<Playlist*> unnumbered;
                for (auto* playlist : categoryPlaylists) {
                    auto order = GetLevelOrderFromFileName(playlist->path);
                    if (order >= 0)
                        byLevel[order].push_back(playlist);
                    else
                        unnumbered.push_back(playlist);
                }
                for (auto& pair : byLevel) {
                    if (pair.second.size() == 1) {
                        out.push_back((CustomLevelPack*) pair.second.front()->playlistCS);
                        continue;
                    }
                    CustomLevelPack* merged = nullptr;
                    try {
                        merged = GetMergedLevelPack(currentGuild, pair.first, pair.second);
                    } catch (std::exception const& exc) {
                        LOG_ERROR("Failed to merge category playlists for level {}: {}", pair.first, exc.what());
                    } catch (...) {
                        LOG_ERROR("Failed to merge category playlists for level {}", pair.first);
                    }
                    if (merged) {
                        out.push_back(merged);
                    } else {
                        // Fall back to the separate category playlists if merging fails.
                        for (auto* playlist : pair.second)
                            out.push_back((CustomLevelPack*) playlist->playlistCS);
                    }
                }
                for (auto* playlist : unnumbered)
                    out.push_back((CustomLevelPack*) playlist->playlistCS);
            }
            else {
                for (auto* playlist : categoryPlaylists)
                    out.push_back((CustomLevelPack*) playlist->playlistCS);
            }
            outSelectedIndex = 0;
            return true;
        }

        // Root: GuildSaber folder tiles first, then all non GuildSaber entries.
        for (auto const& guild : guilds)
            out.push_back(MakeGuildPack(guild));
        int firstNonFolder = -1;
        for (auto* pack : basePacks) {
            if (!pack)
                continue;
            if (firstNonFolder < 0)
                firstNonFolder = (int) out.size();
            out.push_back(pack);
        }
        outSelectedIndex = firstNonFolder >= 0 ? firstNonFolder : 0;
        return true;
    }

    bool PrepareList(
        System::Collections::Generic::IReadOnlyList_1<BeatmapLevelPack*>* input,
        int originalSelectedIndex,
        std::vector<BeatmapLevelPack*>& out,
        int& outSelectedIndex
    ) {
        std::vector<BeatmapLevelPack*> inputPacks;
        if (!ReadPackList(input, inputPacks))
            return false;
        // Never transform a display list that we created.
        for (auto* pack : inputPacks) {
            if (IsFolderPack(pack))
                return false;
        }
        bool isCustomSongsList = false;
        for (auto* pack : inputPacks) {
            if (!pack)
                continue;
            std::string id = (std::string) pack->packID;
            if (id.starts_with(CustomLevelPackPrefixID)) {
                isCustomSongsList = true;
                break;
            }
        }
        if (!isCustomSongsList)
            return false;

        basePacks.clear();
        for (auto* pack : inputPacks) {
            if (!pack)
                continue;
            auto* playlist = GetPlaylistWithPrefix((std::string) pack->packID);
            if (playlist && IsGuildSaberPlaylist(playlist))
                continue;
            basePacks.push_back(pack);
        }

        BeatmapLevelPack* selectedPack = nullptr;
        if (originalSelectedIndex >= 0 && (size_t) originalSelectedIndex < inputPacks.size())
            selectedPack = inputPacks[originalSelectedIndex];

        BuildCurrentList(out, outSelectedIndex);
        if (selectedPack) {
            for (size_t i = 0; i < out.size(); i++) {
                if (out[i] == selectedPack) {
                    outSelectedIndex = (int) i;
                    break;
                }
            }
        }
        return true;
    }

    bool HandleFolderClick(
        BeatmapLevelPack* pack,
        std::vector<BeatmapLevelPack*>& out,
        int& outSelectedIndex
    ) {
        if (!IsFolderPack(pack))
            return false;
        std::string id = (std::string) pack->packID;
        std::string remainder = id.substr(std::string(FolderPrefix).size());
        if (remainder == "Back") {
            if (mode == Mode::Category) {
                mode = Mode::Guild;
                currentCategory.clear();
            } else if (mode == Mode::Guild) {
                mode = Mode::Root;
                currentGuild.clear();
                currentCategory.clear();
            } else {
                mode = Mode::Root;
            }
            LOG_INFO("Folder view: Back");
        } else if (remainder.starts_with("Guild/")) {
            mode = Mode::Guild;
            currentGuild = remainder.substr(std::string("Guild/").size());
            currentCategory.clear();
            LOG_INFO("Folder view: guild {}", currentGuild);
        } else if (remainder.starts_with("Category/")) {
            auto rest = remainder.substr(std::string("Category/").size());
            auto slash = rest.find('/');
            if (slash == std::string::npos || slash == 0 || slash + 1 >= rest.size())
                return false;
            mode = Mode::Category;
            currentGuild = rest.substr(0, slash);
            currentCategory = rest.substr(slash + 1);
            LOG_INFO("Folder view: category {}/{}", currentGuild, currentCategory);
        } else {
            return false;
        }
        try {
            BuildCurrentList(out, outSelectedIndex);
        } catch (std::exception const& exc) {
            LOG_ERROR("Folder view: failed to open folder: {}", exc.what());
            out.clear();
            outSelectedIndex = 0;
            return false;
        } catch (...) {
            LOG_ERROR("Folder view: failed to open folder");
            out.clear();
            outSelectedIndex = 0;
            return false;
        }
        return true;
    }

    void OnLevelCategorySelected() {
        mode = Mode::Root;
        currentGuild.clear();
        currentCategory.clear();
        basePacks.clear();
    }

    void Reset() {
        mode = Mode::Root;
        currentGuild.clear();
        currentCategory.clear();
        basePacks.clear();
        // ClearLoadedImages already destroyed all cached sprite objects
        folderCovers.clear();
    }

    void RefreshCovers() {
        for (auto& pair : folderCovers) {
            if (pair.second)
                RemoveCachedSprite(pair.second);
        }
        folderCovers.clear();
    }
}
