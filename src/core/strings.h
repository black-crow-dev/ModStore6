// Every text the player reads, in English and Portuguese.
#pragma once
#include <initializer_list>
#include <string>

namespace ms {
enum class Lang { English, Portuguese };
void setLang(Lang lang);
Lang lang();
Lang systemLang();

#define MODSTORE_TEXTS(T) \
    T(Close, "Close", "Fechar") \
    T(Select, "Select", "Selecionar") \
    T(Back, "Back", "Voltar") \
    T(EmptyTitle, "The store opens here", "A loja abre aqui") \
    T(EmptyBody, "The list of mods arrives with the next version.", "A lista de mods chega na próxima versão.")

enum class S {
#define T(name, en, pt) name,
    MODSTORE_TEXTS(T)
#undef T
    Count
};
const char* tr(S text);
std::string tr(S text, std::initializer_list<std::string> values);   // {0}, {1}... are replaced
}
