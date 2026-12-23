#pragma once

#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/i_event_reminder_delivery_repository.h"

namespace daypick::infrastructure {

/**
 * @brief SQLite implementation of the reminder-delivery history.
 */
class SqliteEventReminderDeliveryRepository final : public IEventReminderDeliveryRepository {
public:
    explicit SqliteEventReminderDeliveryRepository(SqliteDatabase& database);

    [[nodiscard]] bool wasDelivered(std::int64_t eventId,
                                    const std::string& eventStart,
                                    const std::string& reminderType) const override;

    bool recordDelivery(std::int64_t eventId,
                        const std::string& eventStart,
                        const std::string& reminderType,
                        const std::string& deliveredAt) override;

private:
    SqliteDatabase& database_;
};

} // namespace daypick::infrastructure
