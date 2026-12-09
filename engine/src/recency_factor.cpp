#include "moveout/recency_factor.hpp"

namespace moveout {

namespace {
constexpr int kRecentDays = 90;
constexpr int kYearDays = 365;
}  // namespace

std::string RecencyFactor::name() const { return "recency"; }

// Breach dates are not account activity, so only email/SMS dates count.
FactorResult RecencyFactor::evaluate(const Account& account, const Context& context) const {
    const std::string table = "recency";
    const auto last = account.lastActivity();
    if (!last) {
        return result(config().value(table, "undated"), "No dated activity was seen, so recency is unknown.");
    }
    const int days = last->daysUntil(context.today);
    if (days <= kRecentDays) {
        return result(config().value(table, "within_90_days"), "The latest activity was within the last 90 days.");
    }
    if (days <= kYearDays) {
        return result(config().value(table, "within_365_days"), "The latest activity was within the last year.");
    }
    return result(config().value(table, "older"), "The latest activity was more than a year ago.");
}

}  // namespace moveout
