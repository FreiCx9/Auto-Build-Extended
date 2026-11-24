#include <Geode/Geode.hpp>

$on_mod(Loaded) {
    geode::log::info("AutoBuildExtended {} loaded", geode::Mod::get()->getVersion().toVString());
}
