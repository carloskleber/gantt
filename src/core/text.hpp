// Utilitários de texto portáteis (sem <locale>, <iostream> ou <regex>, para manter o exe pequeno).
#pragma once
#include <string>
#include <vector>

namespace gantt {

std::wstring trim(const std::wstring& s);
std::wstring toWString(long long v);
// Inteiro com sinal opcional; aceita espaços nas pontas. false se vazio ou inválido.
bool parseInt(const std::wstring& s, int& out);
std::wstring lower(const std::wstring& s);   // só ASCII e Latin-1

// UTF-8 <-> wstring (UTF-16 no Windows, UTF-32 no Linux). Sequências inválidas viram U+FFFD.
std::wstring fromUtf8(const std::string& s);
std::string  toUtf8(const std::wstring& s);

// Número de caracteres visíveis (conta pares substitutos como um).
size_t displayLength(const std::wstring& s);

} // namespace gantt
