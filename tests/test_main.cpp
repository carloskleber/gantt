#include "check.hpp"

int main() {
    int failedCases = 0;
    for (const auto& c : check::cases()) {
        int before = check::failures();
        c.fn();
        bool ok = check::failures() == before;
        if (!ok) ++failedCases;
        std::printf("%s %s\n", ok ? "[ ok ]" : "[FALHA]", c.name);
    }
    std::printf("\n%zu casos, %d com falha, %d verifica\xC3\xA7\xC3\xB5" "es falharam\n",
                check::cases().size(), failedCases, check::failures());
    return check::failures() ? 1 : 0;
}
