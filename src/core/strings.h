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
    T(Loading, "Getting the list of mods...", "Buscando a lista de mods...") \
    T(NoList, "The list of mods could not be loaded", "Não foi possível carregar a lista de mods") \
    T(NoListBody, "Check your internet connection and try again.", "Verifique sua conexão com a internet e tente de novo.") \
    T(TryAgain, "Try again", "Tentar de novo") \
    T(Offline, "Offline: this is the last list that was saved", "Sem conexão: esta é a última lista salva") \
    T(ModCount, "{0} mods", "{0} mods")

enum class S {
#define T(name, en, pt) name,
    MODSTORE_TEXTS(T)
#undef T
    Count
};
const char* tr(S text);
std::string tr(S text, std::initializer_list<std::string> values);   // {0}, {1}... are replaced
}
