#include "moveout/text_util.hpp"

#include <array>

namespace moveout {
namespace text {

namespace {
bool isAlnum(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// Second-level public suffixes we handle explicitly (CLAUDE.md section 10).
const std::array<const char*, 24> kTwoLevelSuffixes = {
    "co.uk", "org.uk", "ac.uk", "gov.uk", "me.uk", "ltd.uk", "plc.uk", "com.au",
    "net.au", "org.au", "edu.au", "gov.au", "co.jp", "ne.jp", "or.jp", "ac.jp",
    "com.br", "net.br", "org.br", "co.nz", "co.za", "com.mx", "com.tr", "co.in"};
}  // namespace

std::string toLower(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::string trim(const std::string& s) {
    const char* ws = " \t\r\n\f\v";
    const auto b = s.find_first_not_of(ws);
    if (b == std::string::npos) return "";
    const auto e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

bool startsWith(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::size_t utf8Length(const std::string& s) {
    std::size_t n = 0;
    for (unsigned char c : s) {
        if ((c & 0xC0) != 0x80) ++n;  // count every byte that is not a continuation byte
    }
    return n;
}

bool hasDigitRun(const std::string& s, std::size_t n) {
    std::size_t run = 0;
    for (char c : s) {
        if (c >= '0' && c <= '9') {
            if (++run >= n) return true;
        } else {
            run = 0;
        }
    }
    return false;
}

std::string alnumLower(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (isAlnum(c)) out += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return out;
}

static bool findWord(const std::string& hay, const std::string& needle, bool wholeWord) {
    if (needle.empty()) return false;
    std::size_t pos = hay.find(needle);
    while (pos != std::string::npos) {
        const bool startOk = pos == 0 || !isAlnum(hay[pos - 1]) || !isAlnum(needle.front());
        const std::size_t end = pos + needle.size();
        const bool endOk = !wholeWord || end >= hay.size() || !isAlnum(hay[end]) || !isAlnum(needle.back());
        if (startOk && endOk) return true;
        pos = hay.find(needle, pos + 1);
    }
    return false;
}

bool containsWord(const std::string& lowerHay, const std::string& needle) {
    return findWord(lowerHay, needle, true);
}

bool containsWordPrefix(const std::string& lowerHay, const std::string& needle) {
    return findWord(lowerHay, needle, false);
}

namespace {
// Second labels that registries commonly use under a country TLD ("co.kr", "com.cn", "ac.lv", "gov.pl").
const std::array<const char*, 26> kGenericSecondLabels = {
    "ac", "co", "com", "edu", "gov", "net", "org", "mil", "ne", "or", "go", "gob", "nom",
    "sch", "ltd", "plc", "me", "gen", "biz", "info", "int", "firm", "in", "lg", "ed", "nic"};
// Hosting domains whose subdomains belong to different people (a few common ones from the Public Suffix
// List's private section). Anything below them is never merged.
const std::array<const char*, 16> kSharedHosting = {
    "github.io", "gitlab.io", "herokuapp.com", "appspot.com", "blogspot.com", "netlify.app", "vercel.app",
    "pages.dev", "workers.dev", "azurewebsites.net", "cloudfront.net", "amazonaws.com", "firebaseapp.com",
    "web.app", "glitch.me", "ngrok.io"};
}  // namespace

std::optional<std::string> registrableDomainIfCertain(const std::string& domainIn) {
    std::string d = toLower(trim(domainIn));
    while (!d.empty() && d.back() == '.') d.pop_back();
    if (!looksLikeDomain(d) || d.find("..") != std::string::npos || d.back() == '-') return std::nullopt;
    for (unsigned char c : d) {
        if (c >= 0x80) return std::nullopt;  // masked digits or other non-ASCII: not a reliable domain
    }
    const std::string reg = registrableDomain(d);
    for (const char* suffix : kTwoLevelSuffixes) {
        if (reg == suffix) return std::nullopt;  // only the public suffix itself
    }
    for (const char* host : kSharedHosting) {
        if (reg == host) return std::nullopt;
    }
    const auto dot = reg.find('.');
    if (dot == std::string::npos) return std::nullopt;
    if (reg.find('.', dot + 1) == std::string::npos) {  // exactly two labels: check that it is not a suffix
        const std::string second = reg.substr(0, dot);
        const std::string tld = reg.substr(dot + 1);
        if (tld.size() == 2) {
            for (const char* g : kGenericSecondLabels) {
                if (second == g) return std::nullopt;  // "com.cn", "ac.lv": probably a multi-part suffix
            }
        }
    }
    return reg;
}

std::string registrableDomain(const std::string& domainIn) {
    std::string d = toLower(trim(domainIn));
    while (!d.empty() && d.back() == '.') d.pop_back();
    const auto last = d.rfind('.');
    if (last == std::string::npos || last == 0) return d;
    const auto second = d.rfind('.', last - 1);
    if (second == std::string::npos) return d;  // already "name.tld"
    const std::string lastTwo = d.substr(second + 1);
    for (const char* suffix : kTwoLevelSuffixes) {
        if (lastTwo == suffix) {
            if (second == 0) return d;
            const auto third = d.rfind('.', second - 1);
            return third == std::string::npos ? d : d.substr(third + 1);
        }
    }
    return lastTwo;
}

bool looksLikeDomain(const std::string& s) {
    // "name.tld" or longer: ASCII letters, digits, '-' and '.', or masked digits (UTF-8 bytes),
    // at least one dot that is neither first nor last. No spaces, no '@'.
    if (s.empty() || s.front() == '.' || s.find('.') == std::string::npos) return false;
    for (unsigned char c : s) {
        const bool ok = isAlnum(static_cast<char>(c)) || c == '-' || c == '.' || c >= 0x80;
        if (!ok) return false;
    }
    return true;
}

SenderParts parseSender(const std::string& senderIn) {
    SenderParts p;
    const std::string sender = trim(senderIn);
    const auto lt = sender.rfind('<');
    const auto gt = sender.rfind('>');
    if (lt != std::string::npos && gt != std::string::npos && gt > lt) {
        p.address = trim(sender.substr(lt + 1, gt - lt - 1));
        std::string name = trim(sender.substr(0, lt));
        if (name.size() >= 2 && name.front() == '"' && name.back() == '"') name = name.substr(1, name.size() - 2);
        p.displayName = trim(name);
    } else if (sender.find('@') != std::string::npos && sender.find(' ') == std::string::npos) {
        p.address = sender;
    } else {
        p.displayName = sender;
    }
    const auto at = p.address.rfind('@');
    if (at != std::string::npos) {
        std::string domain = toLower(trim(p.address.substr(at + 1)));
        while (!domain.empty() && (domain.back() == '.' || domain.back() == '>')) domain.pop_back();
        p.domain = domain;
    } else if (looksLikeDomain(p.address)) {
        // Address-free form written by backend/sanitize.py: "Revolut <revolut.com>".
        std::string domain = toLower(p.address);
        while (!domain.empty() && domain.back() == '.') domain.pop_back();
        p.domain = domain;
    }
    return p;
}

}  // namespace text
}  // namespace moveout
