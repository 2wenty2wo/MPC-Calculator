// SPDX-License-Identifier: AGPL-3.0-only
#include "calculator/calculator_settings.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>

std::filesystem::path calculator_settings_path() {
    std::error_code ec;
    auto executable = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (ec) return {};
    std::ifstream marker(executable.parent_path() / "sd-folder");
    std::string directory;
    if (!std::getline(marker, directory) || directory.size() > 4096) return {};
    std::filesystem::path folder(directory);
    if (!folder.is_absolute() || (folder.filename() != "sample-base" && folder.filename() != "mpc-calculator"))
        return {};
    return folder / ".mpc-calculator-settings";
}

CalculatorSettings load_calculator_settings(const std::filesystem::path& path) {
    CalculatorSettings settings;
    if (path.empty()) return settings;
    std::ifstream file(path);
    std::string line;
    // A truncated, oversized or invalid settings file falls back to defaults.
    char buffer[64];
    if (!file.getline(buffer, sizeof buffer)) return settings;
    line = buffer;
    if (line.size() != 10 || line.compare(0, 4, "v1: ") != 0 ||
        (line[4] != '0' && line[4] != '1') || line[5] != ' ' ||
        (line[6] != '0' && line[6] != '1') || line[7] != ' ' ||
        line[8] < '0' || line[8] > '2' || line[9] != ';') return settings;
    settings.layout = PadLayout(line[4] - '0');
    settings.click = line[6] == '1';
    settings.brightness = CalculatorSettings::Brightness(line[8] - '0');
    return settings;
}

bool save_calculator_settings(const std::filesystem::path& path, const CalculatorSettings& settings) {
    if (path.empty()) return false;
    std::string temporary = path.string() + ".XXXXXX";
    int fd = mkstemp(temporary.data());
    if (fd < 0) return false;
    char line[] = "v1: 0 0 0;\n";
    line[4] += int(settings.layout);
    line[6] += settings.click;
    line[8] += int(settings.brightness);
    ssize_t count;
    do { count = write(fd, line, sizeof line - 1); } while (count < 0 && errno == EINTR);
    bool saved = count == sizeof line - 1 && fsync(fd) == 0;
    if (close(fd) != 0) saved = false;
    if (saved && rename(temporary.c_str(), path.c_str()) == 0) return true;
    unlink(temporary.c_str());
    return false;
}
