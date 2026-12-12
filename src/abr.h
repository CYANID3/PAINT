#pragma once
// Чтение наборов кистей Photoshop (.abr): версии 1, 2 и 6+ (отпечатки-картинки).
// Вычисляемые круглые кисти Photoshop пропускаются — круглые кисти в программе и так есть.
#include <cstdint>
#include <string>
#include <vector>

struct AbrBrush {
    std::string name;
    int w = 0, h = 0;
    std::vector<uint8_t> gray;   // 255 — краска, 0 — пусто
    float spacing = -1;          // интервал, доля размера (если удалось прочитать)
};

bool loadAbr(const std::string& path, std::vector<AbrBrush>& out, std::string& err);
