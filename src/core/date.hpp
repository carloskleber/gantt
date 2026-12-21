// Datas como número inteiro de dias desde 1970-01-01 (calendário gregoriano proléptico).
#pragma once
#include <cstdint>
#include <string>

namespace gantt {

using Day = int32_t;

struct Civil { int y; int m; int d; };

Day   daysFromCivil(int y, int m, int d);
Civil civilFromDays(Day z);
int   weekday(Day z);            // 0 = domingo ... 6 = sábado
int   daysInMonth(int y, int m);
bool  isValidCivil(int y, int m, int d);

// "aaaa-mm-dd". Retorna false se inválida.
bool parseIso(const std::wstring& s, Day& out);
std::wstring formatIso(Day d);

// "dd/mm/aaaa", "dd/mm/aa" (20aa) ou "dd/mm" (ano de refYear). Também aceita '-' e '.'.
bool parseBr(const std::wstring& s, Day& out, int refYear);
std::wstring formatBr(Day d);         // dd/mm/aaaa
std::wstring formatBrShort(Day d);    // dd/mm/aa

// Data de hoje (relógio do sistema, UTC).
Day today();

} // namespace gantt
