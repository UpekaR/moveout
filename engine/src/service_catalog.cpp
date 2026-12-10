#include "moveout/service_catalog.hpp"

#include <fstream>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "moveout/errors.hpp"
#include "moveout/text_util.hpp"

namespace moveout {

namespace {
using nlohmann::json;

std::string requireString(const json& obj, const char* key, const std::string& where) {
    if (!obj.contains(key) || !obj[key].is_string() || obj[key].get<std::string>().empty()) {
        throw ConfigError("services.json: " + where + " needs a non-empty string '" + key + "'");
    }
    return obj[key].get<std::string>();
}

std::string optionalString(const json& obj, const char* key, const std::string& where) {
    if (!obj.contains(key)) return {};
    if (!obj[key].is_string()) throw ConfigError("services.json: " + where + " '" + key + "' must be a string");
    return obj[key].get<std::string>();
}

// "  Bolt   Food " -> "bolt food": lower case, single spaces, trimmed.
std::string normaliseName(const std::string& s) {
    std::string out;
    bool space = false;
    for (char c : text::toLower(text::trim(s))) {
        const bool ws = c == ' ' || c == '\t' || c == '\r' || c == '\n';
        if (ws) {
            space = true;
            continue;
        }
        if (space && !out.empty()) out += ' ';
        space = false;
        out += c;
    }
    return out;
}

std::vector<std::string> stringList(const json& obj, const char* key, const std::string& where) {
    std::vector<std::string> out;
    if (!obj.contains(key)) return out;
    if (!obj[key].is_array()) throw ConfigError("services.json: " + where + " '" + key + "' must be a list");
    for (const auto& v : obj[key]) {
        if (!v.is_string() || v.get<std::string>().empty()) {
            throw ConfigError("services.json: " + where + " '" + key + "' must contain non-empty strings");
        }
        out.push_back(text::toLower(text::trim(v.get<std::string>())));
    }
    return out;
}
}  // namespace

ServiceCatalog::ServiceCatalog(const std::string& servicesJsonPath) {
    std::ifstream in(servicesJsonPath, std::ios::binary);
    if (!in) throw ConfigError("services.json not found in the config directory");
    std::stringstream buffer;
    buffer << in.rdbuf();

    json root;
    try {
        root = json::parse(buffer.str());
    } catch (const json::exception&) {
        throw ConfigError("services.json is not valid JSON");
    }
    if (!root.is_object()) throw ConfigError("services.json must be a JSON object");
    if (!root.contains("services") || !root["services"].is_array() || root["services"].empty()) {
        throw ConfigError("services.json needs a non-empty 'services' list");
    }

    std::set<std::string> ids;
    for (const auto& s : root["services"]) {
        if (!s.is_object()) throw ConfigError("services.json: every service must be an object");
        Service svc;
        svc.id = requireString(s, "id", "a service");
        const std::string where = "service '" + svc.id + "'";
        if (!ids.insert(svc.id).second) throw ConfigError("services.json: duplicate id '" + svc.id + "'");
        svc.name = requireString(s, "name", where);
        svc.category = requireString(s, "category", where);
        if (s.contains("how")) {
            throw ConfigError("services.json: " + where + " uses the old 'how' key; use 'how_email' and/or 'how_phone'");
        }
        svc.howEmail = optionalString(s, "how_email", where);
        svc.howPhone = optionalString(s, "how_phone", where);
        svc.url = optionalString(s, "url", where);
        svc.domains = stringList(s, "domains", where);
        svc.keywords = stringList(s, "keywords", where);
        svc.exactNames = stringList(s, "exact_names", where);
        for (auto& n : svc.exactNames) n = normaliseName(n);
        if (svc.domains.empty() && svc.keywords.empty() && svc.exactNames.empty()) {
            throw ConfigError("services.json: " + where + " needs at least one domain, keyword or exact name");
        }
        services_.push_back(std::move(svc));
    }
    personalDomains_ = stringList(root, "personal_domains", "root");
}

const Service* ServiceCatalog::byDomain(const std::string& domainIn) const {
    std::string domain = text::toLower(text::trim(domainIn));
    while (!domain.empty() && domain.back() == '.') domain.pop_back();
    if (domain.empty()) return nullptr;
    for (const auto& svc : services_) {
        for (const auto& d : svc.domains) {
            if (domain == d || text::endsWith(domain, "." + d)) return &svc;
        }
    }
    return nullptr;
}

const Service* ServiceCatalog::matchKeywords(const std::string& lowerText) const {
    if (lowerText.empty()) return nullptr;
    for (const auto& svc : services_) {
        for (const auto& k : svc.keywords) {
            if (text::containsWord(lowerText, k)) return &svc;
        }
    }
    return nullptr;
}

const Service* ServiceCatalog::matchExactName(const std::string& displayName) const {
    const std::string name = normaliseName(displayName);
    if (name.empty()) return nullptr;
    for (const auto& svc : services_) {
        for (const auto& n : svc.exactNames) {
            if (name == n) return &svc;
        }
    }
    return nullptr;
}

const Service* ServiceCatalog::match(const std::string& sender) const {
    const text::SenderParts parts = text::parseSender(sender);
    if (!parts.domain.empty()) {
        if (const Service* svc = byDomain(parts.domain)) return svc;  // a known domain is the most reliable
        if (isPersonalDomain(parts.domain)) return nullptr;          // a person's mailbox: ignore its display name
    }
    if (const Service* svc = matchExactName(parts.displayName)) return svc;
    return matchKeywords(text::toLower(parts.displayName));
}

const Service* ServiceCatalog::match(const std::string& sender, const std::string& body) const {
    if (const Service* svc = match(sender)) return svc;
    return matchKeywords(text::toLower(body));
}

const Service* ServiceCatalog::byHint(const std::string& hintIn) const {
    const std::string hint = text::toLower(text::trim(hintIn));
    if (hint.empty()) return nullptr;
    if (hint.find('.') != std::string::npos) {
        if (const Service* svc = byDomain(hint)) return svc;
    }
    for (const auto& svc : services_) {
        if (hint == text::toLower(svc.id) || hint == text::toLower(svc.name)) return &svc;
        for (const auto& k : svc.keywords) {
            if (hint == k) return &svc;
        }
        for (const auto& n : svc.exactNames) {
            if (normaliseName(hint) == n) return &svc;
        }
    }
    return nullptr;
}

const Service* ServiceCatalog::byId(const std::string& id) const {
    for (const auto& svc : services_) {
        if (svc.id == id) return &svc;
    }
    return nullptr;
}

bool ServiceCatalog::isPersonalDomain(const std::string& domainIn) const {
    const std::string domain = text::toLower(text::trim(domainIn));
    if (domain.empty()) return false;
    const std::string reg = text::registrableDomain(domain);
    for (const auto& p : personalDomains_) {
        if (text::endsWith(p, ".*")) {
            const std::string label = p.substr(0, p.size() - 2);  // "gmx"
            if (text::startsWith(reg, label + ".")) return true;
        } else if (domain == p || reg == p) {
            return true;
        }
    }
    return false;
}

}  // namespace moveout
