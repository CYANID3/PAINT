// Палитры: именованные наборы цветов, импорт из GIMP (.gpl) и Adobe (.ase), экспорт в .gpl.
#pragma once
#include <array>
#include <string>
#include <vector>

struct Palette {
    std::string name;
    std::vector<std::array<float, 3>> colors;   // 0..1
};

// Читает .gpl или .ase (по содержимому). err — понятная причина, если не вышло.
bool loadPaletteFile(const std::string& path, Palette& out, std::string& err);
bool parseGpl(const std::string& text, Palette& out);
bool parseAse(const unsigned char* d, size_t n, Palette& out);
bool savePaletteGpl(const std::string& path, const Palette& p);
