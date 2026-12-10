#include "daypick/services/settings_service.h"

#include <stdexcept>

namespace daypick::services {

SettingsService::SettingsService(infrastructure::IUserSettingsRepository& repository)
    : repository_(repository) {}

domain::UserSettings SettingsService::getSettings() const {
    return repository_.get();
}

void SettingsService::updateSettings(const domain::UserSettings& settings) {
    std::string error;
    if (!settings.isValid(&error)) {
        throw std::invalid_argument(error);
    }
    repository_.save(settings);
}

} // namespace daypick::services
