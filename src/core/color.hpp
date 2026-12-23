// Cor das barras escolhida pelo usuário, como 0xRRGGBB.
#pragma once
#include <cstdint>
#include <string>

namespace gantt {

using Rgb = uint32_t;

std::wstring colorText(Rgb c);                       // "#rrggbb"
bool parseColor(const std::wstring& s, Rgb& out);    // só "#rrggbb"
// Tom da parte concluída e do contorno: mais escuro que a barra, ou mais claro se ela já for quase preta.
Rgb doneShade(Rgb c);

} // namespace gantt
