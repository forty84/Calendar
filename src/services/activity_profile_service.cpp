#include "daypick/services/activity_profile_service.h"

#include <stdexcept>
#include <utility>

namespace daypick::services {

ActivityProfileService::ActivityProfileService(
    infrastructure::IActivityProfileRepository& repository)
    : repository_(repository) {}

std::vector<domain::ActivityProfile> ActivityProfileService::getAllProfiles() const {
    const auto& builtIns = domain::builtInActivityProfiles();
    auto profiles = repository_.getAll();
    profiles.insert(profiles.begin(), builtIns.begin(), builtIns.end());
    return profiles;
}

std::optional<domain::ActivityProfile> ActivityProfileService::getProfile(
    const std::string& id) const {
    if (const auto* builtIn = domain::findActivityProfile(id); builtIn != nullptr) {
        return *builtIn;
    }
    return repository_.getById(id);
}

domain::ActivityProfile ActivityProfileService::createCustomProfile(
    domain::ActivityProfile profile) {
    profile.type = domain::ActivityType::Custom;
    profile.id.clear();
    profile.builtIn = false;
    std::string error;
    if (!profile.isValid(&error)) {
        throw std::invalid_argument(error);
    }
    return repository_.add(profile);
}

bool ActivityProfileService::updateCustomProfile(
    const std::string& id, domain::ActivityProfile profile) {
    if (domain::findActivityProfile(id) != nullptr) {
        throw std::invalid_argument("Built-in activities cannot be edited.");
    }
    profile.type = domain::ActivityType::Custom;
    profile.id = id;
    profile.builtIn = false;
    std::string error;
    if (!profile.isValid(&error)) {
        throw std::invalid_argument(error);
    }
    return repository_.update(profile);
}

bool ActivityProfileService::deleteCustomProfile(const std::string& id) {
    if (domain::findActivityProfile(id) != nullptr) {
        throw std::invalid_argument("Built-in activities cannot be deleted.");
    }
    return repository_.remove(id);
}

} // namespace daypick::services
