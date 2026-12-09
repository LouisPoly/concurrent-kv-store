#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

namespace kv {

enum class ParseStatus {
    Ok,
    Incomplete,
    Error
};

struct RespCommand {
    std::vector<std::string_view> args;
    size_t consumedBytes = 0;
};

/**
 * Zero-copy RESP2 protocol parser operating directly on input buffer views.
 */
class RespParser {
public:
    static ParseStatus parse(std::string_view input, RespCommand& outCmd);
};

} // namespace kv
