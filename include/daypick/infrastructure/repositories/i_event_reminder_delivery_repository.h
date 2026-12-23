#pragma once

#include <cstdint>
#include <string>

namespace daypick::infrastructure {

/**
 * @brief Stores which reminders have already been delivered to avoid duplicates.
 */
class IEventReminderDeliveryRepository {
public:
    virtual ~IEventReminderDeliveryRepository() = default;

    [[nodiscard]] virtual bool wasDelivered(std::int64_t eventId,
                                            const std::string& eventStart,
                                            const std::string& reminderType) const = 0;

    /**
     * @brief Records a successful delivery.
     * @return false when the delivery was already recorded.
     */
    virtual bool recordDelivery(std::int64_t eventId,
                                const std::string& eventStart,
                                const std::string& reminderType,
                                const std::string& deliveredAt) = 0;
};

} // namespace daypick::infrastructure
