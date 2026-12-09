#include "../src/protocol/RespParser.hpp"
#include "../src/storage/ShardedTable.hpp"
#include "../src/storage/SlabAllocator.hpp"
#include <cstdlib>
#include <iostream>

#define REQUIRE(cond)                                                          \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "Assertion failed: " #cond " at " << __FILE__ << ":"  \
                      << __LINE__ << '\n';                                     \
            std::abort();                                                      \
        }                                                                      \
    } while (0)

using namespace kv;

int main() {
    const std::string wire = "*3\r\n$3\r\nSET\r\n$4\r\nuser\r\n$5\r\nalice\r\n";
    RespCommand cmd;
    REQUIRE(RespParser::parse(wire, cmd) == ParseStatus::Ok);
    REQUIRE(cmd.args.size() == 3);
    REQUIRE(cmd.args[0] == "SET");
    REQUIRE(cmd.args[1] == "user");
    REQUIRE(cmd.args[2] == "alice");

    ShardedTable table;
    table.set("user", "alice");
    REQUIRE(table.get("user").value() == "alice");

    SlabAllocator slab(64);
    void* p = slab.allocate(48);
    REQUIRE(p != nullptr);
    slab.deallocate(p, 48);
    return 0;
}