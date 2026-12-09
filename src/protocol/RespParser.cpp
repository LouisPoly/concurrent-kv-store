#include "RespParser.hpp"
#include <charconv>

namespace kv {

namespace {

bool findCrlf(std::string_view sv, size_t start, size_t& crlfPos) {
    const size_t pos = sv.find("\r\n", start);
    if (pos == std::string_view::npos) return false;
    crlfPos = pos;
    return true;
}

bool parseInt(std::string_view sv, long long& out) {
    if (sv.empty()) return false;
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), out);
    return ec == std::errc() && ptr == sv.data() + sv.size();
}

} // namespace

ParseStatus RespParser::parse(std::string_view input, RespCommand& outCmd) {
    outCmd.args.clear();
    outCmd.consumedBytes = 0;

    if (input.empty()) {
        return ParseStatus::Incomplete;
    }

    // Support inline commands (e.g., "PING\r\n" or "SET k v\r\n")
    if (input[0] != '*') {
        size_t lineEnd = 0;
        if (!findCrlf(input, 0, lineEnd)) {
            return ParseStatus::Incomplete;
        }
        std::string_view line = input.substr(0, lineEnd);
        size_t cursor = 0;
        while (cursor < line.size()) {
            while (cursor < line.size() && line[cursor] == ' ') ++cursor;
            if (cursor >= line.size()) break;
            size_t end = cursor;
            while (end < line.size() && line[end] != ' ') ++end;
            outCmd.args.push_back(line.substr(cursor, end - cursor));
            cursor = end;
        }
        if (outCmd.args.empty()) {
            return ParseStatus::Error;
        }
        outCmd.consumedBytes = lineEnd + 2;
        return ParseStatus::Ok;
    }

    size_t pos = 0;
    size_t lineEnd = 0;
    if (!findCrlf(input, pos + 1, lineEnd)) {
        return ParseStatus::Incomplete;
    }

    long long arrayLen = 0;
    if (!parseInt(input.substr(pos + 1, lineEnd - (pos + 1)), arrayLen) || arrayLen <= 0 || arrayLen > 1024) {
        return ParseStatus::Error;
    }

    pos = lineEnd + 2;
    outCmd.args.reserve(static_cast<size_t>(arrayLen));

    for (long long i = 0; i < arrayLen; ++i) {
        if (pos >= input.size()) return ParseStatus::Incomplete;
        if (input[pos] != '$') return ParseStatus::Error;

        if (!findCrlf(input, pos + 1, lineEnd)) {
            return ParseStatus::Incomplete;
        }

        long long bulkLen = 0;
        if (!parseInt(input.substr(pos + 1, lineEnd - (pos + 1)), bulkLen) || bulkLen < 0) {
            return ParseStatus::Error;
        }

        pos = lineEnd + 2;
        const size_t len = static_cast<size_t>(bulkLen);
        if (pos + len + 2 > input.size()) {
            return ParseStatus::Incomplete;
        }
        if (input[pos + len] != '\r' || input[pos + len + 1] != '\n') {
            return ParseStatus::Error;
        }

        outCmd.args.push_back(input.substr(pos, len));
        pos += len + 2;
    }

    outCmd.consumedBytes = pos;
    return ParseStatus::Ok;
}

} // namespace kv
