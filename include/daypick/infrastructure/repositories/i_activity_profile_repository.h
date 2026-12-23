#pragma once

#include "daypick/domain/activity_profile.h"

#include <optional>
#include <string>
#include <vector>

namespace daypick::infrastructure {

/** @brief Persistence contract for user-created activity profiles. */
class IActivityProfileRepository {
public:
    virtual ~IActivityProfileRepository() = default;

    [[nodiscard]] virtual std::vector<domain::ActivityProfile> getAll() const = 0;
    [[nodiscard]] virtual std::optional<domain::ActivityProfile> getById(
        const std::string& id) const = 0;
    virtual domain::ActivityProfile add(const domain::ActivityProfile& profile) = 0;
    virtual bool update(const domain::ActivityProfile& profile) = 0;
    virtual bool remove(const std::string& id) = 0;
};

} // namespace daypick::infrastructure
