/*
 * test_ec_dry.cpp — Dry-run test (Y520_DRY=1) of the toggle logic without hardware.
 *
 * Build: g++ -std=c++17 -DY520_TEST tests/test_ec_dry.cpp src/ec/Y520EC.cpp -o /tmp/test_ec_dry
 * Run: Y520_DRY=1 /tmp/test_ec_dry
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "../src/ec/Y520EC.h"

#include <cassert>
#include <cstdlib>
#include <iostream>

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        std::cerr << "FAIL: " << msg << " (" << __LINE__ << ")\n"; \
        return 1; \
    } \
    std::cout << "PASS: " << msg << "\n"; \
} while (0)

int main() {
    // Force dry-run even if the environment does not set it.
    setenv("Y520_DRY", "1", 1);
    CHECK(Y520EC::is_dry_run(), "dry-run activo via Y520_DRY=1");

    Y520EC ec;

    // initialize() must not throw without root in dry-run.
    try {
        ec.initialize();
    } catch (const std::exception& e) {
        std::cerr << "FAIL: initialize() threw in dry-run: " << e.what() << "\n";
        return 1;
    }
    std::cout << "PASS: initialize() without real IO\n";

    // ec_wait must neither block nor throw in dry-run.
    try {
        ec.ec_wait(Y520EC::EC_SC, 0x02, 0x00);
    } catch (const std::exception& e) {
        std::cerr << "FAIL: ec_wait threw in dry-run: " << e.what() << "\n";
        return 1;
    }
    std::cout << "PASS: ec_wait returns immediately in dry-run\n";

    // Initial state: off.
    ec.deactivate();
    CHECK(!ec.is_active(), "after deactivate() is_active()==false");

    // Enable and verify.
    ec.activate();
    CHECK(ec.is_active(), "after activate() is_active()==true");
    CHECK(ec.ec_read(Y520EC::EXTREME_COOLING_REGISTER) == Y520EC::ACTIVATE,
          "register 0xBD==0x40 after activate()");

    // Toggle logic: on -> off -> on.
    bool s1 = ec.toggle();
    CHECK(!s1 && !ec.is_active(), "toggle() turns off (on->off)");
    bool s2 = ec.toggle();
    CHECK(s2 && ec.is_active(), "toggle() turns on (off->on)");

    // Direct write/read of another simulated register.
    ec.ec_write(0x10, 0xAB);
    CHECK(ec.ec_read(0x10) == 0xAB, "ec_write/ec_read symmetric in dry-run");

    // detect_supported() must be true in dry-run (simulates a Y520).
    CHECK(ec.detect_supported(), "detect_supported()==true in dry-run");

    std::cout << "ALL DRY TESTS PASSED\n";
    return 0;
}
