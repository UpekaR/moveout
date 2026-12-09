#include "moveout/evidence.hpp"

#include <utility>

namespace moveout {

int signalStrengthHundredths(Signal s) {
    switch (s) {
        case Signal::CodeOrReset: return 90;
        case Signal::VerifyOrWelcome: return 70;
        case Signal::ReceiptOrOrder: return 60;
        case Signal::NoSignal: return 40;
        case Signal::Newsletter: return 30;
    }
    return 40;
}

std::string signalName(Signal s) {
    switch (s) {
        case Signal::CodeOrReset: return "a login or reset code";
        case Signal::VerifyOrWelcome: return "a verification or welcome message";
        case Signal::ReceiptOrOrder: return "a receipt or order";
        case Signal::NoSignal: return "a message";
        case Signal::Newsletter: return "a newsletter or offer";
    }
    return "a message";
}

Evidence::Evidence(std::string senderKey, std::optional<Date> date)
    : senderKey_(std::move(senderKey)), date_(std::move(date)) {}

}  // namespace moveout
