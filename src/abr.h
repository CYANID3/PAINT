#pragma once
// Чтение наборов кистей Photoshop (.abr): версии 1, 2 и 6–10.
// Форма — картинка-отпечаток (samp) или вычисляемая круглая кисть; настройки пресета (desc) разбираются
// как дерево дескрипторов Photoshop и переводятся в динамику кисти. Чего движок пока не умеет —
// перечисляется в unsupported, а не подменяется похожим.
#include "brush_dyn.h"
#include <cstdint>
#include <string>
#include <vector>

struct AbrBrush {
    std::string name;
    int w = 0, h = 0;
    std::vector<uint8_t> gray;   // 255 — краска, 0 — пусто (пусто у вычисляемой круглой кисти)
    bool computed = false;       // круглая кисть Photoshop: форма — круг с жёсткостью
    float diameter = 0;          // размер из файла, px (0 — неизвестен)
    float hardness = 1;          // жёсткость круглой кисти, 0…1
    float spacing = -1;          // интервал, доля размера (если удалось прочитать)
    bool spacingOff = false;     // в Photoshop интервал выключен (отпечатки по скорости)
    // настройки пресета (раздел desc)
    bool hasPreset = false;
    float angle = 0;             // поворот отпечатка, градусы (против часовой, как в Photoshop)
    float roundness = 1;         // сплющенность: 1 — как есть
    bool flipX = false, flipY = false;
    Dynamics dyn;                // связи динамики из Shape Dynamics, Transfer, Color Dynamics, Scattering
    float scatter = 0;           // рассеивание, доли размера
    int count = 1;               // отпечатков за шаг (Scattering → Count)
    bool wet = false;            // влажные края
    // двойная кисть (Dual Brush)
    bool dual = false; std::string dualUuid; float dualDiam = 0, dualSp = .25f, dualScatter = 0; int dualCount = 1, dualMode = 0;
    int dualW = 0, dualH = 0; std::vector<uint8_t> dualGray;
    // текстура (узор из раздела patt)
    std::string texId; float texScale = 1, texDepth = 1; bool texInvert = false; int texMode = 0;
    int texW = 0, texH = 0; std::vector<uint8_t> texGray; std::string texName;
    std::vector<std::string> unsupported;   // что из файла движок пока не умеет
};

bool loadAbr(const std::string& path, std::vector<AbrBrush>& out, std::string& err);
