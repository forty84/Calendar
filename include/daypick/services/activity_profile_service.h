#pragma once

#include "daypick/domain/activity_profile.h"
#include "daypick/infrastructure/repositories/i_activity_profile_repository.h"

#include <optional>
#include <string>
#include <vector>

namespace daypick::services {

/** @brief Manages built-in and user-created activity profiles. */
class ActivityProfileService {
public:
    explicit ActivityProfileService(infrastructure::IActivityProfileRepository& repository);

    [[nodiscard]] std::vector<domain::ActivityProfile> getAllProfiles() const;
    [[nodiscard]] std::optional<domain::ActivityProfile> getProfile(
        const std::string& id) const;
    domain::ActivityProfile createCustomProfile(domain::ActivityProfile profile);
    bool updateCustomProfile(const std::string& id, domain::ActivityProfile profile);
    bool deleteCustomProfile(const std::string& id);

private:
    infrastructure::IActivityProfileRepository& repository_;
};

} // namespace daypick::services
