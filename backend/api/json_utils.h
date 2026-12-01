#pragma once
// backend/api/json_utils.h
//
// Lightweight JSON serializer and parser helpers for MarketSim REST API.
// Avoids external dependencies while safely handling JSON strings, numbers,
// arrays, and objects.

#include <cmath>
#include <cstdint>
#include <iomanip>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace marketsim::api {

inline std::string escapeJsonString(const std::string& input) {
    std::ostringstream ss;
    for (char c : input) {
        switch (c) {
            case '"':  ss << "\\\""; break;
            case '\\': ss << "\\\\"; break;
            case '\b': ss << "\\b"; break;
            case '\f': ss << "\\f"; break;
            case '\n': ss << "\\n"; break;
            case '\r': ss << "\\r"; break;
            case '\t': ss << "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    ss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c);
                } else {
                    ss << c;
                }
                break;
        }
    }
    return ss.str();
}

inline std::string formatInrPaise(int64_t paise) {
    bool neg = paise < 0;
    int64_t absPaise = std::abs(paise);
    int64_t rupees = absPaise / 100;
    int64_t remainingPaise = absPaise % 100;

    std::ostringstream ss;
    if (neg) ss << "-";
    ss << rupees << "." << std::setw(2) << std::setfill('0') << remainingPaise;
    return ss.str();
}

inline std::string formatInrDouble(double inr) {
    int64_t paise = static_cast<int64_t>(std::llround(inr * 100.0));
    return formatInrPaise(paise);
}

// Minimalist parser that extracts field values from a flat JSON object
class SimpleJsonParser {
public:
    explicit SimpleJsonParser(const std::string& json) : json_(json) {}

    std::optional<std::string> getString(const std::string& key) const {
        std::string needle = "\"" + key + "\"";
        size_t pos = json_.find(needle);
        if (pos == std::string::npos) return std::nullopt;

        pos = json_.find(':', pos + needle.length());
        if (pos == std::string::npos) return std::nullopt;

        // Skip whitespace
        pos = json_.find_first_not_of(" \t\n\r", pos + 1);
        if (pos == std::string::npos || json_[pos] != '"') return std::nullopt;

        size_t start = pos + 1;
        std::string val;
        for (size_t i = start; i < json_.length(); ++i) {
            if (json_[i] == '\\' && i + 1 < json_.length()) {
                val += json_[i + 1];
                ++i;
            } else if (json_[i] == '"') {
                return val;
            } else {
                val += json_[i];
            }
        }
        return std::nullopt;
    }

    std::optional<int64_t> getInt64(const std::string& key) const {
        std::string needle = "\"" + key + "\"";
        size_t pos = json_.find(needle);
        if (pos == std::string::npos) return std::nullopt;

        pos = json_.find(':', pos + needle.length());
        if (pos == std::string::npos) return std::nullopt;

        pos = json_.find_first_not_of(" \t\n\r", pos + 1);
        if (pos == std::string::npos) return std::nullopt;

        // If enclosed in quotes:
        if (json_[pos] == '"') {
            size_t end = json_.find('"', pos + 1);
            if (end == std::string::npos) return std::nullopt;
            try {
                return std::stoll(json_.substr(pos + 1, end - pos - 1));
            } catch (...) {
                return std::nullopt;
            }
        }

        size_t end = json_.find_first_of(",}\t\n\r ", pos);
        std::string sub = json_.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        try {
            return std::stoll(sub);
        } catch (...) {
            return std::nullopt;
        }
    }

    std::optional<double> getDouble(const std::string& key) const {
        std::string needle = "\"" + key + "\"";
        size_t pos = json_.find(needle);
        if (pos == std::string::npos) return std::nullopt;

        pos = json_.find(':', pos + needle.length());
        if (pos == std::string::npos) return std::nullopt;

        pos = json_.find_first_not_of(" \t\n\r", pos + 1);
        if (pos == std::string::npos) return std::nullopt;

        if (json_[pos] == '"') {
            size_t end = json_.find('"', pos + 1);
            if (end == std::string::npos) return std::nullopt;
            try {
                return std::stod(json_.substr(pos + 1, end - pos - 1));
            } catch (...) {
                return std::nullopt;
            }
        }

        size_t end = json_.find_first_of(",}\t\n\r ", pos);
        std::string sub = json_.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        try {
            return std::stod(sub);
        } catch (...) {
            return std::nullopt;
        }
    }

    std::optional<bool> getBool(const std::string& key) const {
        std::string needle = "\"" + key + "\"";
        size_t pos = json_.find(needle);
        if (pos == std::string::npos) return std::nullopt;

        pos = json_.find(':', pos + needle.length());
        if (pos == std::string::npos) return std::nullopt;

        pos = json_.find_first_not_of(" \t\n\r", pos + 1);
        if (pos == std::string::npos) return std::nullopt;

        if (json_.compare(pos, 4, "true") == 0) return true;
        if (json_.compare(pos, 5, "false") == 0) return false;
        return std::nullopt;
    }

private:
    std::string json_;
};

} // namespace marketsim::api
