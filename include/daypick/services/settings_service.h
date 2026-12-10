#pragma once

#include "daypick/infrastructure/repositories/i_user_settings_repository.h"

namespace daypick::services {

/** @brief Validates and coordinates reading and updating user settings. */
class SettingsService {
public:
    explicit SettingsService(infrastructure::IUserSettingsRepository& repository);

    [[nodiscard]] domain::UserSettings getSettings() const;
    void updateSettings(const domain::UserSettings& settings);

private:
    infrastructure::IUserSettingsRepository& repository_;
};

} // namespace daypick::services
