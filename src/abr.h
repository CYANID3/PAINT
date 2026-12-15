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
    // настройки пресета Photoshop (раздел desc), если они там есть
    bool hasPreset = false;
    float angle = 0;             // поворот отпечатка, градусы (против часовой, как в Photoshop)
    float roundness = 1;         // сплющенность: 1 — как есть
    bool flipX = false, flipY = false;
    bool sizePressure = false;   // размер от нажима пера
    bool opPressure = false;     // непрозрачность от нажима
    bool followDir = false;      // поворот по направлению штриха
    float angleJitter = 0;       // случайный поворот, 0..1
    float scatter = 0;           // рассеивание, доли размера
};

bool loadAbr(const std::string& path, std::vector<AbrBrush>& out, std::string& err);
