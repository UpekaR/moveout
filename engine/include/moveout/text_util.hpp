#pragma once

#include <cstddef>
#include <string>

// Small, locale-independent text helpers (ASCII case folding only, so behaviour is
// deterministic on every platform). Free functions, not a class.
namespace moveout {
namespace text {

std::string toLower(const std::string& s);
std::string trim(const std::string& s);
bool startsWith(const std::string& s, const std::string& prefix);
bool endsWith(const std::string& s, const std::string& suffix);

// Number of Unicode code points in a UTF-8 string (invalid bytes count as one each).
std::size_t utf8Length(const std::string& s);

// True if `s` contains a run of at least `n` consecutive ASCII digits.
bool hasDigitRun(const std::string& s, std::size_t n);

// Lower-case ASCII letters and digits only ("Nova-Pay!" -> "novapay").
std::string alnumLower(const std::string& s);

// `needle` (lower case) occurs in `lowerHay` as a whole word: no letter or digit on either side.
bool containsWord(const std::string& lowerHay, const std::string& needle);
// `needle` occurs at the start of a word ("verif" matches "verification").
bool containsWordPrefix(const std::string& lowerHay, const std::string& needle);

// "mail.revolut.com" -> "revolut.com", "a.example.co.uk" -> "example.co.uk".
std::string registrableDomain(const std::string& domain);

struct SenderParts {
    std::string displayName;  // trimmed, quotes removed
    std::string address;      // as given inside <...>, or the whole sender if it is an address
    std::string domain;       // lower case part after the last '@'; or the bracketed value itself when it
                              // has no '@' but looks like a domain ("Revolut <revolut.com>"); else empty
};

// True for "revolut.com", "mail.example.co.uk": letters, digits, '-', '.', masked digits; has an inner dot.
bool looksLikeDomain(const std::string& s);

// Splits "Revolut <no-reply@revolut.com>" or the sanitised "Revolut <revolut.com>" into display name,
// address and domain.
SenderParts parseSender(const std::string& sender);

}  // namespace text
}  // namespace moveout
