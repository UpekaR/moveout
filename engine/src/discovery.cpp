#include "moveout/discovery.hpp"

#include <map>
#include <set>

#include "moveout/breach_evidence.hpp"
#include "moveout/email_evidence.hpp"
#include "moveout/sms_evidence.hpp"
#include "moveout/text_util.hpp"

namespace moveout {

namespace {
bool anyWordPrefix(const std::string& lower, std::initializer_list<const char*> words) {
    for (const char* w : words) {
        if (text::containsWordPrefix(lower, w)) return true;
    }
    return false;
}

// Normalised sender used to group items into streams. A real address ("no-reply@revolut.com") is the key.
// Address-free senders from backend/sanitize.py ("person-kxqzvbtm <gmail.com>") use the whole sender, so
// two different people on one free-mail domain stay separate streams.
std::string emailSenderKey(const std::string& sender, const text::SenderParts& p) {
    if (p.address.find('@') != std::string::npos) return text::toLower(p.address);
    return text::toLower(text::trim(sender));
}

std::string smsSenderKey(const std::string& sender) {
    const std::string key = text::alnumLower(sender);
    return key.empty() ? "masked" : key;  // fully masked numbers share one key
}
}  // namespace

Discovery::Discovery(const ServiceCatalog& catalog) : catalog_(catalog) {}

Signal Discovery::classify(const std::string& textIn, bool hasCode) {
    const std::string t = text::toLower(textIn);
    if (hasCode || anyWordPrefix(t, {"code", "reset", "password", "passcode"})) return Signal::CodeOrReset;
    if (anyWordPrefix(t, {"verify", "verification", "confirm", "welcome"})) return Signal::VerifyOrWelcome;
    if (anyWordPrefix(t, {"receipt", "order", "invoice", "payment received"})) return Signal::ReceiptOrOrder;
    if (anyWordPrefix(t, {"newsletter", "digest", "offer", "sale", "deal"}) || t.find("% off") != std::string::npos) {
        return Signal::Newsletter;
    }
    return Signal::NoSignal;
}

bool Discovery::hasAccountSignal(const std::string& textIn) {
    const std::string t = text::toLower(textIn);
    return anyWordPrefix(t, {"code", "verify", "verification", "confirm", "password", "reset", "security",
                             "sign in", "sign-in", "login", "log in", "welcome", "account"});
}

DiscoveryResult Discovery::discover(const std::vector<RawEvidence>& evidence) const {
    DiscoveryResult result;
    std::map<std::string, Account*> byId;

    auto accountFor = [&](const std::string& id, const std::string& name, const std::string& category,
                          bool inCatalog) -> Account& {
        const auto it = byId.find(id);
        if (it != byId.end()) return *it->second;
        result.accounts.push_back(std::make_unique<Account>(id, name, category, inCatalog));
        Account* acc = result.accounts.back().get();
        byId[id] = acc;
        return *acc;
    };

    std::vector<const RawEvidence*> unknownBreaches;  // handled after email and SMS (Phase 5 merge)
    for (const auto& item : evidence) {
        if (item.source == "email") {
            const text::SenderParts parts = text::parseSender(item.sender);
            const Signal sig = classify(item.text, item.hasCode);
            const Service* svc = catalog_.match(item.sender);  // sender only, never the subject
            if (svc) {
                accountFor(svc->id, svc->name, svc->category, true)
                    .addEvidence(std::make_unique<EmailEvidence>(emailSenderKey(item.sender, parts), item.date, sig, item.hasCode));
                continue;
            }
            if (parts.domain.empty()) {
                ++result.ignoredUnmatched;
                continue;
            }
            if (catalog_.isPersonalDomain(parts.domain)) {
                ++result.ignoredPersonal;  // a person, not a service
                continue;
            }
            if (!item.hasCode && !hasAccountSignal(item.text)) {
                ++result.ignoredUnmatched;
                continue;
            }
            const std::string reg = text::registrableDomain(parts.domain);
            accountFor("u:" + reg, reg, "unknown", false)
                .addEvidence(std::make_unique<EmailEvidence>(emailSenderKey(item.sender, parts), item.date, sig, item.hasCode));
        } else if (item.source == "sms") {
            const Signal sig = classify(item.text, item.hasCode);
            const std::string key = smsSenderKey(item.sender);
            const Service* svc = catalog_.match(item.sender, item.text);
            if (svc) {
                accountFor(svc->id, svc->name, svc->category, true)
                    .addEvidence(std::make_unique<SmsEvidence>(key, item.date, sig, item.hasCode));
                continue;
            }
            if (!item.hasCode) {
                ++result.ignoredUnmatched;
                continue;
            }
            const std::string shown = text::trim(item.sender);
            accountFor("u:sms:" + key, shown.empty() ? "Unknown SMS sender" : shown, "unknown", false)
                .addEvidence(std::make_unique<SmsEvidence>(key, item.date, sig, item.hasCode));
        } else {  // breach
            const std::string hint = text::trim(item.serviceHint);
            const Service* svc = catalog_.byHint(hint);
            auto breach = std::make_unique<BreachEvidence>("breach:" + text::toLower(hint), item.date, item.classes);
            if (svc) {
                accountFor(svc->id, svc->name, svc->category, true).addEvidence(std::move(breach));
            } else {
                unknownBreaches.push_back(&item);
            }
        }
    }
    // A breach of a site that is not in the catalog joins the unknown email account of the same registrable
    // domain ("u:<domain>") on an exact match only, never by name similarity. When the domain cannot be
    // determined with confidence the breach keeps its own "b:" account. Each folded breach site counts once in
    // merged_duplicates.
    std::set<std::string> foldedBreaches;
    for (const RawEvidence* item : unknownBreaches) {
        const std::string hint = text::trim(item->serviceHint);
        const std::string hintKey = text::toLower(hint);
        auto breach = std::make_unique<BreachEvidence>("breach:" + hintKey, item->date, item->classes);
        const std::optional<std::string> reg = text::registrableDomainIfCertain(hint);
        const auto existing = reg ? byId.find("u:" + *reg) : byId.end();
        if (existing != byId.end()) {
            existing->second->addEvidence(std::move(breach));
            if (foldedBreaches.insert(existing->first + "|" + hintKey).second) ++result.mergedDuplicates;
        } else {
            accountFor("b:" + hintKey, hint, "unknown", false).addEvidence(std::move(breach));
        }
    }
    for (const auto& acc : result.accounts) {
        std::set<std::string> senders;
        for (const auto& e : acc->evidence()) {
            if (e->source() == "email" || e->source() == "sms") senders.insert(e->source() + "|" + e->senderKey());
        }
        if (senders.size() > 1) result.mergedDuplicates += static_cast<int>(senders.size()) - 1;
    }
    return result;
}

}  // namespace moveout
