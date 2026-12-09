#pragma once

#include <string>
#include <vector>

#include "moveout/service.hpp"

namespace moveout {

// Known services and free-mail domains, loaded from config/services.json.
class ServiceCatalog {
public:
    explicit ServiceCatalog(const std::string& servicesJsonPath);  // throws ConfigError

    // Overload 1 (email or SMS sender only). Order of trust: sender domain, then the whole display
    // name / SMS sender ID equal to an exact name, then distinctive keywords. Display names on
    // free-mail domains are never trusted (anyone can call a gmail.com account "Revolut").
    const Service* match(const std::string& sender) const;
    // Overload 2 (SMS): the sender as above, then distinctive keywords in the message body
    // (exact names are never searched in message text).
    const Service* match(const std::string& sender, const std::string& text) const;

    // "mail.revolut.com" -> Revolut (exact domain or any subdomain of a catalog domain).
    const Service* byDomain(const std::string& domain) const;
    // Breach hints: domain, id, name or keyword (case-insensitive equality).
    const Service* byHint(const std::string& hint) const;
    const Service* byId(const std::string& id) const;

    // Free-mail providers (people, not services). Entries like "gmx.*" match any TLD.
    bool isPersonalDomain(const std::string& domain) const;

    const std::vector<Service>& services() const { return services_; }

private:
    const Service* matchKeywords(const std::string& lowerText) const;
    const Service* matchExactName(const std::string& displayName) const;

    std::vector<Service> services_;
    std::vector<std::string> personalDomains_;
};

}  // namespace moveout
