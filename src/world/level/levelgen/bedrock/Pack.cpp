#include "world/level/levelgen/bedrock/Pack.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace perlite::bedrock {

    namespace fs = std::filesystem;

    namespace {
        bool ReadJson(const fs::path& path, json::Value& out) {
            std::ifstream in(path, std::ios::binary);
            if (!in)
                return false;
            std::stringstream ss;
            ss << in.rdbuf();
            // Behavior pack documents use JSON with comments and trailing commas. Keep
            // the network JSON parser strict; normalize only these trusted local assets.
            const std::string text = ss.str();
            std::string clean;
            clean.reserve(text.size());
            bool quoted = false;
            for (size_t i = 0; i < text.size(); ++i) {
                char ch = text[i];
                if (quoted) {
                    clean += ch;
                    if (ch == '\\' && i + 1 < text.size()) clean += text[++i];
                    else if (ch == '"') quoted = false;
                } else if (ch == '"') {
                    clean += ch;
                    quoted = true;
                } else if (ch == '/' && i + 1 < text.size() && text[i+1] == '/') {
                    while (i + 1 < text.size() && text[i+1] != '\n') ++i;
                    clean += ' ';
                } else if (ch == '/' && i + 1 < text.size() && text[i+1] == '*') {
                    i += 2;
                    while (i + 1 < text.size() && !(text[i] == '*' && text[i+1] == '/')) ++i;
                    if (i + 1 == text.size()) return false;
                    ++i;
                    clean += ' ';
                } else clean += ch;
            }
            std::string normalized;
            normalized.reserve(clean.size());
            quoted = false;
            for (size_t i = 0; i < clean.size(); ++i) {
                const char ch = clean[i];
                if (quoted) {
                    normalized += ch;
                    if (ch == '\\' && i + 1 < clean.size()) normalized += clean[++i];
                    else if (ch == '"') quoted = false;
                } else if (ch == '"') {
                    normalized += ch;
                    quoted = true;
                } else if (ch == ',') {
                    const auto next = clean.find_first_not_of(" \r\n\t", i + 1);
                    if (next == std::string::npos || (clean[next] != ']' && clean[next] != '}')) normalized += ch;
                } else normalized += ch;
            }
            return json::Parse(normalized, out);
        }

        // Identifier of a feature or rule document: the description identifier inside its one top-level object.
        std::string Identifier(const json::Value& doc) {
            for (const auto& [key, body] : doc.members)
                if (key != "format_version" && body.IsObject()) {
                    const std::string id = body["description"]["identifier"].String();
                    if (!id.empty())
                        return id;
                }
            return {};
        }

        void LoadFolder(const fs::path& dir, std::map<std::string, json::Value>& into) {
            std::error_code ec;
            if (!fs::is_directory(dir, ec))
                return;
            std::vector<fs::path> files;
            for (const auto& entry : fs::recursive_directory_iterator(dir, ec))
                if (entry.is_regular_file() && entry.path().extension() == ".json")
                    files.push_back(entry.path());
            std::sort(files.begin(), files.end());
            for (const auto& path : files) {
                json::Value doc;
                if (!ReadJson(path, doc))
                    continue;
                std::string id = Identifier(doc);
                if (id.empty())
                    continue;
                into[id] = std::move(doc);
            }
        }
    }

    std::shared_ptr<const Pack> Pack::Load(const std::string& folder, std::string& error) {
        auto pack = std::make_shared<Pack>();
        pack->folder = folder;
        std::error_code ec;
        const fs::path biomes = fs::path(folder) / "biomes";
        if (!fs::is_directory(biomes, ec)) {
            error = "the vanilla behavior pack at " + folder + " has no biomes folder";
            return nullptr;
        }
        for (const auto& entry : fs::directory_iterator(biomes, ec)) {
            const std::string name = entry.path().filename().string();
            const std::string suffix = ".biome.json";
            if (name.size() <= suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
                continue;
            json::Value doc;
            if (!ReadJson(entry.path(), doc))
                continue;
            pack->biomes[name.substr(0, name.size() - suffix.size())] = std::move(doc);
        }
        if (pack->biomes.empty()) {
            error = "the vanilla behavior pack at " + folder + " has no biome documents";
            return nullptr;
        }
        LoadFolder(fs::path(folder) / "features", pack->features);
        LoadFolder(fs::path(folder) / "feature_rules", pack->featureRules);
        LoadFolder(fs::path(folder) / "spawn_rules", pack->spawnRules);
        return pack;
    }

    const json::Value* Pack::BiomeComponents(const std::string& name) const {
        const auto it = biomes.find(name);
        if (it == biomes.end())
            return nullptr;
        const json::Value& c = it->second["minecraft:biome"]["components"];
        return c.IsObject() ? &c : nullptr;
    }
}
