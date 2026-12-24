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
    T(ModCount, "{0} mods", "{0} mods") \
    T(Source, "Mod list by aVIary. Descriptions are written by its team and the authors.", "Lista de mods do aVIary. As descrições são da equipe dele e dos autores.") \
    T(SwitchTab, "Switch tab", "Mudar de aba") \
    T(Discover, "Discover", "Descobrir") \
    T(Categories, "Categories", "Categorias") \
    T(Featured, "Featured", "Destaque") \
    T(Popular, "Popular", "Populares") \
    T(New, "New", "Novos") \
    T(Updated, "Recently updated", "Atualizados recentemente") \
    T(ByName, "A to Z", "A a Z") \
    T(SeeAll, "See all", "Ver todos") \
    T(Gameplay, "Gameplay", "Jogabilidade") \
    T(Vehicles, "Vehicles", "Veículos") \
    T(Menus, "Menus", "Menus") \
    T(Tools, "Tools", "Ferramentas") \
    T(Camera, "Camera", "Câmera") \
    T(Music, "Music", "Música") \
    T(Characters, "Characters", "Personagens") \
    T(Other, "Other", "Outros") \
    T(About, "About", "Sobre") \
    T(HowTo, "How to use it", "Como usar") \
    T(Changes, "What's new in {0}", "Novidades da versão {0}") \
    T(Works, "Works on Vodka", "Funciona no Vodka") \
    T(VersionWord, "Version", "Versão") \
    T(Released, "Released", "Lançada em") \
    T(Size, "Download size", "Tamanho") \
    T(Downloads, "Downloads", "Downloads") \
    T(Licence, "License", "Licença") \
    T(Hotkeys, "Hotkeys", "Atalhos") \
    T(Needs, "Needs", "Precisa de") \
    T(Conflicts, "Conflicts with", "Conflita com") \
    T(Homepage, "Page", "Página") \
    T(GoneTitle, "This mod is no longer in the list", "Este mod não está mais na lista") \
    T(GoneBody, "It may have been taken out by its author.", "O autor pode ter retirado o mod.") \
    T(Search, "Search", "Buscar") \
    T(SearchHint, "Type a name, an author or what it does", "Digite um nome, um autor ou o que o mod faz") \
    T(SearchPad, "Press A to type", "Aperte A para digitar") \
    T(NothingFound, "No mods found. Try another word or fewer filters.", "Nenhum mod encontrado. Tente outra palavra ou menos filtros.") \
    T(All, "All", "Todos") \
    T(AllMods, "All mods", "Todos os mods") \
    T(UpdatedShort, "Updated", "Atualizados") \
    T(Alone, "Needs no other mod", "Não precisa de outro mod") \
    T(NoAdult, "Hide 18+", "Ocultar 18+") \
    T(Space, "Space", "Espaço") \
    T(Clear, "Clear", "Limpar") \
    T(Done, "Done", "Pronto")

enum class S {
#define T(name, en, pt) name,
    MODSTORE_TEXTS(T)
#undef T
    Count
};
const char* tr(S text);
std::string tr(S text, std::initializer_list<std::string> values);   // {0}, {1}... are replaced
}
