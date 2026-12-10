#include "moveout/request.hpp"

#include <algorithm>
#include <set>

#include "moveout/errors.hpp"
#include "moveout/text_util.hpp"

namespace moveout {

namespace {
using nlohmann::json;

void rejectUnknownKeys(const json& obj, const std::set<std::string>& allowed, const std::string& where) {
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (allowed.count(it.key()) == 0) throw ValidationError("unknown field in " + where);
    }
}

std::string checkedString(const json& v, const std::string& field) {
    if (!v.is_string()) throw ValidationError(field + " must be a string");
    const std::string s = v.get<std::string>();
    if (text::utf8Length(s) > RequestParser::kMaxString) {
        throw ValidationError(field + " is longer than 300 characters");
    }
    return s;
}

std::string requiredString(const json& obj, const char* key, const std::string& where) {
    if (!obj.contains(key)) throw ValidationError("missing field " + where + key);
    return checkedString(obj[key], where + key);
}

std::string requiredEnum(const json& obj, const char* key, const std::vector<std::string>& allowed,
                         const std::string& where) {
    const std::string v = requiredString(obj, key, where);
    if (std::find(allowed.begin(), allowed.end(), v) == allowed.end()) {
        throw ValidationError("unknown value for " + where + key);
    }
    return v;
}

std::optional<Date> optionalDate(const json& obj, const char* key, const std::string& field) {
    if (!obj.contains(key) || obj[key].is_null()) return std::nullopt;
    const std::string s = checkedString(obj[key], field);
    try {
        return Date(s);
    } catch (const ValidationError&) {
        throw ValidationError(field + " must be an ISO date (YYYY-MM-DD) or null");
    }
}

bool optionalBool(const json& obj, const char* key, const std::string& field) {
    if (!obj.contains(key)) return false;
    if (!obj[key].is_boolean()) throw ValidationError(field + " must be true or false");
    return obj[key].get<bool>();
}

// Engine boundary (CLAUDE.md section 11 and 2a item 6): free text must arrive sanitized.
// Rejecting here is a second line of defence behind backend/sanitize.py.
void requireMasked(const std::string& s, const std::string& field, bool allowAddress) {
    if (text::hasDigitRun(s, 4)) {
        throw ValidationError(field + " contains unmasked digits; digits must be masked before analysis");
    }
    if (!allowAddress && s.find('@') != std::string::npos) {
        throw ValidationError(field + " must not contain email addresses");
    }
}

RawEvidence parseEvidence(const json& item, std::size_t index) {
    const std::string where = "evidence[" + std::to_string(index) + "].";
    if (!item.is_object()) throw ValidationError("evidence[" + std::to_string(index) + "] must be an object");
    RawEvidence ev;
    ev.source = requiredEnum(item, "source", {"email", "sms", "breach"}, where);
    if (ev.source == "breach") {
        rejectUnknownKeys(item, {"source", "service_hint", "date", "classes"}, where.substr(0, where.size() - 1));
        ev.serviceHint = requiredString(item, "service_hint", where);
        if (text::trim(ev.serviceHint).empty()) throw ValidationError(where + "service_hint must not be empty");
        requireMasked(ev.serviceHint, where + "service_hint", false);
        ev.date = optionalDate(item, "date", where + "date");
        if (item.contains("classes")) {
            const json& cls = item["classes"];
            if (!cls.is_array()) throw ValidationError(where + "classes must be a list of strings");
            if (cls.size() > RequestParser::kMaxClasses) throw ValidationError(where + "classes has too many entries");
            for (const auto& c : cls) ev.classes.push_back(checkedString(c, where + "classes[]"));
        }
        return ev;
    }
    rejectUnknownKeys(item, {"source", "sender", "text", "date", "has_code"}, where.substr(0, where.size() - 1));
    ev.sender = requiredString(item, "sender", where);
    requireMasked(ev.sender, where + "sender", true);
    if (item.contains("text") && !item["text"].is_null()) ev.text = checkedString(item["text"], where + "text");
    requireMasked(ev.text, where + "text", false);
    ev.date = optionalDate(item, "date", where + "date");
    ev.hasCode = optionalBool(item, "has_code", where + "has_code");
    return ev;
}
}  // namespace

Request RequestParser::parse(const json& j) {
    if (!j.is_object()) throw ValidationError("request must be a JSON object");
    rejectUnknownKeys(j,
                      {"schema_version", "today", "identifier", "scenario", "deadline", "breach_check",
                       "verification", "synthetic", "evidence", "user_states", "source", "reports"},
                      "request");

    if (!j.contains("schema_version")) throw ValidationError("missing field schema_version");
    if (!j["schema_version"].is_number_integer() || j["schema_version"].get<long long>() != 1) {
        throw ValidationError("unsupported schema_version (expected 1)");
    }

    if (!j.contains("today")) throw ValidationError("missing field today");
    const std::string todayIso = checkedString(j["today"], "today");
    std::optional<Date> today;
    try {
        today = Date(todayIso);
    } catch (const ValidationError&) {
        throw ValidationError("today must be an ISO date (YYYY-MM-DD)");
    }
    Request r(*today);

    if (!j.contains("identifier") || !j["identifier"].is_object()) {
        throw ValidationError("missing field identifier (an object with type and provider)");
    }
    const json& id = j["identifier"];
    if (id.contains("value")) throw ValidationError("identifier values must not be sent to the engine");
    rejectUnknownKeys(id, {"type", "provider"}, "identifier");
    r.identifierType = requiredEnum(id, "type", {"email", "phone"}, "identifier.");
    r.provider = requiredEnum(id, "provider", {"gmail", "icloud", "outlook", "yahoo", "inboxlv", "other", "none"},
                              "identifier.");

    r.scenario = requiredEnum(j, "scenario",
                              {"phone_change", "graduation", "leaving_job", "closing_email", "moving_country"}, "");
    // Scenario must fit the identifier type (Phase 3): phone_change is for numbers; graduation, leaving_job
    // and closing_email are for email addresses; moving_country fits both.
    const bool fits = r.scenario == "moving_country" ||
                      (r.identifierType == "phone") == (r.scenario == "phone_change");
    if (!fits) {
        throw ValidationError("scenario " + r.scenario + " does not apply to " +
                              (r.identifierType == "phone" ? "a phone number" : "an email address"));
    }
    r.deadline = optionalDate(j, "deadline", "deadline");
    r.breachCheck = requiredEnum(j, "breach_check", {"not_checked", "checked", "unavailable"}, "");
    r.verification = requiredEnum(j, "verification", {"email_otp", "simulated", "none"}, "");
    if (!j.contains("synthetic")) throw ValidationError("missing field synthetic");
    r.synthetic = optionalBool(j, "synthetic", "synthetic");

    // Phase 4 (additive): where the evidence came from. Absent -> derived. Demo and synthetic must agree, so a
    // report can never present synthetic data as a real scan or the other way round.
    if (j.contains("source")) {
        r.source = requiredEnum(j, "source", {"live", "import", "demo"}, "");
    } else if (r.synthetic) {
        r.source = "demo";
    } else {
        r.source = r.verification == "none" ? "import" : "live";
    }
    if ((r.source == "demo") != r.synthetic) throw ValidationError("source demo requires synthetic true, and only it");

    // Phase 4 (additive): which report texts to embed. Default keeps the Phase 3 response (Markdown only).
    if (j.contains("reports")) {
        const json& reps = j["reports"];
        if (!reps.is_array()) throw ValidationError("reports must be a list");
        for (const auto& rep : reps) {
            const std::string f = checkedString(rep, "reports[]");
            if (f != "markdown" && f != "html") throw ValidationError("unknown value in reports (markdown or html)");
            if (std::find(r.reports.begin(), r.reports.end(), f) != r.reports.end()) {
                throw ValidationError("duplicate value in reports");
            }
            r.reports.push_back(f);
        }
    } else {
        r.reports = {"markdown"};
    }

    if (!j.contains("evidence") || !j["evidence"].is_array()) throw ValidationError("missing field evidence (a list)");
    const json& ev = j["evidence"];
    if (ev.size() > kMaxEvidence) throw ValidationError("too many evidence items (limit 20000)");
    r.evidence.reserve(ev.size());
    for (std::size_t i = 0; i < ev.size(); ++i) {
        r.evidence.push_back(parseEvidence(ev[i], i));
        if (r.evidence.back().source == "breach" && r.breachCheck != "checked") {
            throw ValidationError("breach evidence requires breach_check \"checked\"");
        }
    }

    if (j.contains("user_states") && !j["user_states"].is_null()) {
        const json& states = j["user_states"];
        if (!states.is_object()) throw ValidationError("user_states must be an object");
        if (states.size() > kMaxUserStates) throw ValidationError("too many user_states entries");
        for (auto it = states.begin(); it != states.end(); ++it) {
            if (it.key().empty() || text::utf8Length(it.key()) > kMaxStateKey) {
                throw ValidationError("user_states keys must be 1 to 100 characters");
            }
            const json& st = it.value();
            if (!st.is_object()) throw ValidationError("every user_states entry must be an object");
            rejectUnknownKeys(st, {"status", "confirmed_active", "confirmed_dependency"}, "user_states entry");
            UserState us;
            us.status = statusFromString(requiredEnum(st, "status", allStatusNames(), "user_states entry "));
            us.confirmedActive = optionalBool(st, "confirmed_active", "user_states entry confirmed_active");
            us.confirmedDependency = optionalBool(st, "confirmed_dependency", "user_states entry confirmed_dependency");
            r.userStates[it.key()] = us;
        }
    }
    return r;
}

}  // namespace moveout
