#include "base.h"

#include <print>
#include <string_view>

int main() {
    Arena *arena = arena_create(64 << 20);
    Str greeting = str_clone(arena, "psx2 base online");
    std::println("{}", std::string_view((char const *)greeting.data, (uz)greeting.len));
    arena_destroy(arena);
    return 0;
}
