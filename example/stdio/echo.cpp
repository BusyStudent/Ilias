#include <ilias/platform.hpp>
#include <ilias/signal.hpp>
#include <ilias/task.hpp>
#include <ilias/io.hpp>
#include <iostream>

using namespace ilias;
using namespace ilias::literals;

namespace {

auto loop() -> IoTask<void> {
    BufReader reader{ Stdin{} };
    Stdout out{};

    std::cout << "Is tty: " << reader.nextLayer().isTty() << '\n';

    while (true) {
        ILIAS_CO_TRYV(co_await out.writeString("in>"));
        ILIAS_CO_TRYV(co_await out.flush());

        ILIAS_CO_TRY(auto line, co_await reader.getline());
        if (line.empty()) {
            break;
        }
        if (line.ends_with('\r')) {
            line.pop_back();
        }
        ILIAS_CO_TRYV(co_await out.writeString(line));
        ILIAS_CO_TRYV(co_await out.writeAll("\n"_bin));
        ILIAS_CO_TRYV(co_await out.flush());
    }
    co_return {};
}

} // namespace

void ilias_main() {
    auto [lp, ctrlc] = co_await whenAny(loop(), signal::ctrlC());
    if (lp && !lp->has_value()) {
        ::puts("loop error\n");
    }
    if (ctrlc) {
        ::puts("CTRL-C\n");
    }
}