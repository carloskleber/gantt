// Leitor de XML mínimo, só para frente (pull), suficiente para o MSPDI do MS Project.
// Não valida DTD nem expande entidades externas; prefixos de namespace são descartados.
#pragma once
#include <string>
#include <vector>

namespace gantt {

class XmlReader {
public:
    // Aceita UTF-8, UTF-16 (com BOM) e ISO-8859-1/Windows-1252 declarados no cabeçalho.
    explicit XmlReader(std::string bytes);

    // Avança para o próximo elemento filho do elemento de profundidade 'depth' (0 = documento).
    // false quando o pai fecha, no fim do arquivo ou em erro. Conteúdo não lido é pulado.
    bool nextChild(int depth, std::string& name);
    // Texto do elemento recém-aberto por nextChild (consome até o fechamento).
    std::string text();
    int depth() const { return static_cast<int>(open_.size()); }

    bool failed() const { return failed_; }
    int line() const;                 // linha do ponto atual, para a mensagem de erro

private:
    enum class Ev { Start, End, Text, Eof };
    Ev next();
    Ev fail() { failed_ = true; return Ev::Eof; }
    void decode(size_t a, size_t b);  // trecho de texto com entidades -> chunk_

    std::string s_;
    size_t pos_ = 0;
    std::vector<std::string> open_;
    std::string chunk_;
    bool selfClose_ = false;
    bool failed_ = false;
};

} // namespace gantt
