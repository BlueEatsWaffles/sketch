#include "Paths.hpp"

#include "Util.hpp"

#include <Geode/Geode.hpp>

using namespace geode::prelude;

namespace paths {

namespace {
// Geode's paths are UTF-8 inside; u8path turns that into a proper Windows path
// (so folders with accents or other languages in the name still work).
template <class P>
std::filesystem::path toStd(P const& p) {
    return util::u8path(p.string());
}
}  // namespace

std::filesystem::path save() { return toStd(Mod::get()->getSaveDir()); }
std::filesystem::path game() { return toStd(dirs::getGameDir()); }
std::filesystem::path gdSave() { return toStd(dirs::getSaveDir()); }
std::filesystem::path modsSave() { return toStd(dirs::getModsSaveDir()); }
std::filesystem::path modsConfig() { return toStd(dirs::getModConfigDir()); }
std::filesystem::path package() { return toStd(Mod::get()->getPackagePath()); }

}  // namespace paths
