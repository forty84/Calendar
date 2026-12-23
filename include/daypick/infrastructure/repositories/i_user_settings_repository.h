#pragma once

#include "daypick/domain/user_settings.h"

namespace daypick::infrastructure {

/**
 * @brief Defines persistence operations for the single local user's settings.
 */
class IUserSettingsRepository {
public:
    virtual ~IUserSettingsRepository() = default;

    /** @brief Returns saved settings or application defaults. */
    [[nodiscard]] virtual domain::UserSettings get() const = 0;

    /** @brief Replaces the saved settings. */
    virtual void save(const domain::UserSettings& settings) = 0;
};

} // namespace daypick::infrastructure
