/*
 * Y520EC.h — Embedded Controller access for the Lenovo Y520-15IKBN.
 *
 * C++17 port of ec4Linux.py (kkYrusobad/ExtremeCoolingy520).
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

#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

/// Thrown when ec_wait() runs out of its 100 attempts of 1 ms.
class ECTimeout : public std::runtime_error {
public:
    explicit ECTimeout(const std::string& msg) : std::runtime_error(msg) {}
};

/// Thrown when the machine is not a supported Y520.
class ECUnsupported : public std::runtime_error {
public:
    explicit ECUnsupported(const std::string& msg) : std::runtime_error(msg) {}
};

class Y520EC {
public:
    // EC ports / commands (ported 1:1 from ec4Linux.py).
    static constexpr uint16_t EC_SC = 0x66;
    static constexpr uint16_t EC_DATA = 0x62;
    static constexpr uint8_t  RD_EC = 0x80;
    static constexpr uint8_t  WR_EC = 0x81;
    static constexpr uint8_t  EXTREME_COOLING_REGISTER = 0xBD;
    static constexpr uint8_t  ACTIVATE = 0x40;
    static constexpr uint8_t  DEACTIVATE = 0x00;

    Y520EC();
    ~Y520EC() = default;

    Y520EC(const Y520EC&) = delete;
    Y520EC& operator=(const Y520EC&) = delete;

    /// Enables IO port access (ioperm). Does nothing in dry-run mode.
    /// Throws std::runtime_error if ioperm fails (missing root / CAP_SYS_RAWIO).
    void initialize();

    /// Waits until (inb(port) & flag) == value, 100 attempts x 1 ms.
    /// Throws ECTimeout when it expires.
    void ec_wait(uint16_t port, uint8_t flag, uint8_t value);

    /// Reads one byte from the given EC register (RD_EC=0x80 protocol).
    uint8_t ec_read(uint8_t port);

    /// Writes one byte to the given EC register (WR_EC=0x81 protocol).
    void ec_write(uint8_t port, uint8_t val);

    /// Enables Extreme Cooling (writes 0x40 to 0xBD and verifies by reading back).
    void activate();

    /// Disables Extreme Cooling (writes 0x00 to 0xBD and verifies).
    void deactivate();

    /// Toggles the state and returns the new state (true = active).
    bool toggle();

    /// true if register 0xBD contains 0x40.
    bool is_active();

    /// Checks DMI (LENOVO + chassis 9/10/14) and that 0xBD ∈ {0x40,0x00,0x80}.
    /// Returns true if supported, false otherwise (does not throw,
    /// except for a serious IO error other than "unsupported").
    bool detect_supported();

    /// true when the environment variable Y520_DRY=1 is set.
    static bool is_dry_run();

private:
    bool initialized_ = false;
};
