#include "utils/Lang.hpp"

#include <Geode/loader/Mod.hpp>
#include <Geode/utils/file.hpp>
#include <matjson.hpp>
#include <unordered_map>

using namespace geode::prelude;

namespace autobuild {

std::string tr(std::string_view key) {
    static std::string loadedLang;
    static std::unordered_map<std::string, std::string> strings;

    const auto lang = Mod::get()->getSettingValue<std::string>("language");
    if (lang != loadedLang) {
        loadedLang = lang;
        strings.clear();

        const char* file = (lang == "Spanish") ? "es.json" : "en.json";
        auto res = file::readJson(Mod::get()->getResourcesDir() / file);
        if (res.isOk()) {
            const auto& root = res.unwrap();
            if (root.isObject()) {
                for (const auto& [k, v] : root) {
                    if (v.isString()) {
                        strings[k] = v.asString().unwrap();
                    }
                }
            }
        }
    }

    auto it = strings.find(std::string(key));
    if (it != strings.end()) {
        return it->second;
    }
    return std::string(key);
}

}
