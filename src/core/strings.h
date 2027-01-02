// Every text the player reads, in English and Portuguese.
#pragma once
#include <initializer_list>
#include <string>
#include "core/version.h"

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
    T(SourceOne, "Mod list by aVIary. Descriptions are written by its team and the authors.", "Lista de mods do aVIary. As descrições são da equipe dele e dos autores.") \
    T(Source, "Mod list by aVIary, and some more from GitHub. Descriptions are by its team and the authors.", "Lista de mods do aVIary, e mais alguns do GitHub. As descrições são da equipe dele e dos autores.") \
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
    T(Clothes, "Clothes and looks", "Roupas e visual") \
    T(Cars, "Add-on cars", "Carros add-on") \
    T(Other, "Other", "Outros") \
    T(About, "About", "Sobre") \
    T(HowTo, "How to use it", "Como usar") \
    T(Changes, "What's new in {0}", "Novidades da versão {0}") \
    T(Works, "Works on {0}", "Funciona no {0}") \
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
    T(NothingFoundWhy, "Some mods aren't here: the store only has those it can install by itself.", "Alguns mods não estão aqui: a loja só tem os que ela consegue instalar sozinha.") \
    T(All, "All", "Todos") \
    T(AllMods, "All mods", "Todos os mods") \
    T(UpdatedShort, "Updated", "Atualizados") \
    T(FitsMine, "Made for what I use", "Feitos para o que eu uso") \
    T(MadeForVise, "Made for VISE", "Feito para o VISE") \
    T(ViseRuns, "It was made for VISE. ViceHook runs it here, and parts of it may not work.", "Ele foi feito para o VISE. Aqui quem o roda é o ViceHook, e partes dele podem não funcionar.") \
    T(ViseNewer, "It asks for VISE {0}. For this mod, ViceHook does what VISE {1} does, so it may not work.", "Ele pede o VISE {0}. Para este mod, o ViceHook faz o que o VISE {1} faz, então este mod pode não funcionar.") \
    T(ViseFits, "It was made for VISE. The store looked at its files: ViceHook has everything it uses.", "Ele foi feito para o VISE. A loja olhou os arquivos: o ViceHook tem tudo o que ele usa.") \
    T(ViseLacks, "It was made for VISE. ViceHook doesn't have everything it uses. This may not work: {0}.", "Ele foi feito para o VISE. O ViceHook não tem tudo o que ele usa. Isto pode não funcionar: {0}.") \
    T(ViseLooks, "After the download, the store looks at what it uses and tells you before installing if something is missing.", "Depois de baixar, a loja olha o que ele usa e avisa antes de instalar se faltar alguma coisa.") \
    T(AskLacks, "Install {0} anyway?", "Instalar {0} mesmo assim?") \
    T(AskInstead, "Use {0} instead?", "Usar {0} no lugar?") \
    T(InsteadBody, "It changes the same thing as {0}, and the game can only show one of them.", "Ele muda a mesma coisa que {0}, e o jogo só consegue mostrar um deles.") \
    T(InsteadOff, "The other one is turned off, not removed. You can go back to it in Installed.", "O outro é desativado, não removido. Você pode voltar para ele em Instalados.") \
    T(InsteadYes, "Use this one", "Usar este") \
    T(CarSave, "Do you have one of its cars in your garage, or are you in one? Sell it or leave it, and save the game first. Otherwise that save may stop on a black screen.", "Você tem um carro dele na garagem ou está dentro de um? Venda ou saia dele e salve o jogo antes. Senão esse save pode travar em uma tela preta.") \
    T(Anyway, "Install anyway", "Instalar mesmo assim") \
    T(PartSpawn, "creating people, vehicles and objects", "criar pessoas, veículos e objetos") \
    T(PartMoney, "money and the bank", "dinheiro e banco") \
    T(PartItems, "items, weapons and shops", "itens, armas e lojas") \
    T(PartClothes, "clothes and looks", "roupas e visuais") \
    T(PartPhone, "the phone", "o celular") \
    T(PartMenus, "its menus and pages", "os menus e páginas dele") \
    T(PartPictures, "pictures on the screen", "imagens na tela") \
    T(PartMap, "the map and routes", "o mapa e as rotas") \
    T(PartHints, "hints and objectives", "dicas e objetivos") \
    T(PartSaves, "keeping its progress in the save", "guardar o progresso dele no save") \
    T(PartSound, "radio and engine sounds", "rádio e sons de motor") \
    T(PartMoves, "its own animations", "animações próprias") \
    T(PartStory, "the story", "a história") \
    T(PartCars, "how vehicles drive, break and are tuned", "como os veículos andam, quebram e são modificados") \
    T(PartWeather, "the weather and the light", "o clima e a luz") \
    T(PartCore, "what needs VISE's own program", "o que precisa do programa do VISE") \
    T(PartOther, "other functions of VISE", "outras funções do VISE") \
    T(ViseAway, "Your VISE is in {0}, but the game runs from {1}. Move VISE there and restart the game, and the store can install this.", "O seu VISE está em {0}, mas o jogo roda em {1}. Mova o VISE para lá e reinicie o jogo, e a loja poderá instalar este mod.") \
    T(ViseAwayAll, "Your VISE is in {0}, but the game runs from {1}. The store can't install mods for it until you move it there.", "O seu VISE está em {0}, mas o jogo roda em {1}. A loja não consegue instalar mods para ele até você movê-lo para lá.") \
    T(ViseFix, "Your VISE is in {0}, but the game runs from {1}, so it doesn't work here. The store can copy it there, with its mods and settings. The old one stays.", "O seu VISE está em {0}, mas o jogo roda em {1}, então ele não funciona aqui. A loja pode copiá-lo para lá, com os mods e as configurações dele. O antigo fica onde está.") \
    T(ViseFixAll, "Your VISE is in {0}, but the game runs from {1}. The store can copy it there. The old one stays.", "O seu VISE está em {0}, mas o jogo roda em {1}. A loja pode copiá-lo para lá. O antigo fica onde está.") \
    T(Fix, "Fix", "Corrigir") \
    T(ViseFixed, "VISE is in the right folder now. Restart the game to use it.", "O VISE agora está na pasta certa. Reinicie o jogo para usar.") \
    T(ViseInWay, "Another version of {0} is already in the folder the game runs from. Nothing was changed.", "Já existe outra versão de {0} na pasta de onde o jogo roda. Nada foi alterado.") \
    T(ErrorCopy, "The files couldn't be copied. Check if there is free space on the drive.", "Não foi possível copiar os arquivos. Veja se há espaço livre no disco.") \
    T(ViseIsThere, "You have VISE, but the store can't put mods into its folders here. This one has to be installed by hand.", "Você tem o VISE, mas aqui a loja não consegue colocar mods nas pastas dele. Este precisa ser instalado à mão.") \
    T(ViseOlder, "It asks for VISE {0}, and you have {1}. Update VISE, or this mod may not work.", "Ele pede o VISE {0}, e você tem o {1}. Atualize o VISE, ou este mod pode não funcionar.") \
    T(ViseNoScripts, "It runs on VISE's plugins\\vise-luau.asi, which is missing or turned off. Without it this mod does nothing.", "Ele roda no plugins\\vise-luau.asi do VISE, que falta ou está desligado. Sem ele, este mod não faz nada.") \
    T(ChooseTitle, "What should run your mods?", "O que vai rodar os seus mods?") \
    T(ChooseBody, "{0} needs VISE or ViceHook. Both run mods inside the game, and only one can be on. You can change later in Installed.", "{0} precisa do VISE ou do ViceHook. Os dois rodam mods dentro do jogo, e só um pode ficar ligado. Dá para trocar depois em Instalados.") \
    T(MadeForThis, "This mod was made for it.", "Este mod foi feito para ele.") \
    T(RunsToo, "It runs this mod too, but parts of it may not work.", "Ele também roda este mod, mas partes dele podem não funcionar.") \
    T(AsksNewer, "This mod asks for something newer than it has, so it may not work.", "Este mod pede algo mais novo do que ele tem, então pode não funcionar.") \
    T(CantRun, "It can't run this mod.", "Ele não roda este mod.") \
    T(CantBe, "The store can't put it beside the game here.", "Aqui a loja não consegue colocá-lo ao lado do jogo.") \
    T(RunsCount, "{0} mods in the list were made for it. It also runs {1} made for the other one.", "{0} mods da lista foram feitos para ele. Ele também roda {1} feitos para o outro.") \
    T(UseIt, "Use {0}", "Usar o {0}") \
    T(RunsOn, "Your mods run on {0}.", "Seus mods rodam no {0}.") \
    T(ChangeTo, "Change to {0}", "Trocar para o {0}") \
    T(KeepOne, "Keep {0}", "Ficar com o {0}") \
    T(AskChange, "Change to {0}?", "Trocar para o {0}?") \
    T(AskUse, "Use {0}?", "Usar o {0}?") \
    T(ChangeOff, "{0} is turned off. Nothing of it is deleted, and you can change back in Installed.", "O {0} é desligado. Nada dele é apagado, e dá para voltar em Instalados.") \
    T(ChangeGets, "This is installed: {0}.", "Isto será instalado: {0}.") \
    T(ChangeMoves, "{0} of your mods go along, with their settings.", "{0} dos seus mods vão junto, com as configurações.") \
    T(ChangeMovesOne, "One of your mods goes along, with its settings.", "Um dos seus mods vai junto, com as configurações.") \
    T(ChangeParked, "These run only on {0} and stay off until you change back: {1}.", "Estes só rodam no {0} e ficam desligados até você voltar: {1}.") \
    T(ChangeWoken, "These are turned on again: {0}.", "Estes são ligados de novo: {0}.") \
    T(ChangeDoubt, "These ask for more than {0} has and may not work: {1}.", "Estes pedem mais do que o {0} tem e podem não funcionar: {1}.") \
    T(ChangeLeft, "The store didn't put these in, so it can't move them. They don't run until you change back: {0}.", "A loja não instalou estes, então não consegue movê-los. Eles não rodam até você voltar: {0}.") \
    T(ChangeRestart, "It applies the next time you start the game.", "Vale a partir da próxima vez que você abrir o jogo.") \
    T(ChangeGet, "Change ({0})", "Trocar ({0})") \
    T(Change, "Change", "Trocar") \
    T(MadeForHook, "Made for ViceHook", "Feito para o ViceHook") \
    T(HookRuns, "It was made for ViceHook. VISE runs it here, and parts of it may not work.", "Ele foi feito para o ViceHook. Aqui quem o roda é o VISE, e partes dele podem não funcionar.") \
    T(HookNewer, "It asks for ViceHook {0}. VISE does what ViceHook {1} does, so this mod may not work.", "Ele pede o ViceHook {0}. O VISE faz o que o ViceHook {1} faz, então este mod pode não funcionar.") \
    T(HookFits, "It was made for ViceHook. The store looked at its files: VISE has every function it calls.", "Ele foi feito para o ViceHook. A loja olhou os arquivos: o VISE tem todas as funções que ele chama.") \
    T(HookLacks, "It was made for ViceHook. Functions it calls that VISE doesn't have: {0}. It will probably not start.", "Ele foi feito para o ViceHook. Funções que ele chama e o VISE não tem: {0}. Provavelmente ele não vai iniciar.") \
    T(ChooseLater, "You haven't chosen what runs your mods yet. The store asks when you install this one.", "Você ainda não escolheu o que roda os seus mods. A loja pergunta quando você instalar este.") \
    T(OnlyOn, "This mod runs only on {0}, and you use {1}.", "Este mod só roda no {0}, e você usa o {1}.") \
    T(OnlyOnThis, "This mod runs only on {0}.", "Este mod só roda no {0}.") \
    T(InPlaceOf, "{0} (here {1} does its work)", "{0} (aqui o {1} faz o papel dele)") \
    T(Either, "VISE or ViceHook", "VISE ou ViceHook") \
    T(Behind, "Mods still set up for {1}: {0}. You use {2}, so they don't run.", "Mods ainda preparados para o {1}: {0}. Você usa o {2}, então eles não rodam.") \
    T(NoneRuns, "VISE and ViceHook are both off. Mods that don't run because of it: {0}. Which one do you want to use?", "O VISE e o ViceHook estão desligados. Mods parados por causa disso: {0}. Qual você quer usar?") \
    T(MoveThem, "Move them to {0}", "Mover para o {0}") \
    T(ViseSleeps, "VISE is on, but this game didn't load it, so its mods aren't running. You can change to ViceHook here.", "O VISE está ligado, mas este jogo não o carregou, então os mods dele não estão rodando. Você pode trocar para o ViceHook aqui.") \
    T(HookAndVise, "This needs ViceHook, and ViceHook can't run next to VISE: the game may crash. To use it, change to ViceHook in Installed first.", "Isto precisa do ViceHook, e o ViceHook não pode rodar junto com o VISE: o jogo pode travar. Para usar, troque antes para o ViceHook em Instalados.") \
    T(BothHooks, "VISE and ViceHook are both on. Together they can crash the game or stop other mods from working. Which one do you want to keep?", "O VISE e o ViceHook estão ligados ao mesmo tempo. Juntos, eles podem travar o jogo ou impedir que outros mods funcionem. Com qual você quer ficar?") \
    T(ViseMany, "ViceHook runs 16 mods made for VISE at a time. With this one you would have {0}.", "O ViceHook roda até 16 mods feitos para o VISE por vez. Com este, você teria {0}.") \
    T(HookOlder, "{0}, which you installed by hand, is too old for this mod. The store replaces it with {1} and keeps a copy.", "{0}, que você instalou à mão, é antigo demais para este mod. A loja troca pelo {1} e guarda uma cópia.") \
    T(HookAlso, "Update ViceHook too: {0} to {1}", "Atualizar também o ViceHook: {0} para {1}") \
    T(HookByHand, "You installed your ViceHook by hand. If you update it here, a copy of the old one is kept.", "Você instalou o seu ViceHook à mão. Se atualizar por aqui, uma cópia do antigo fica guardada.") \
    T(HookUnknown, "The store compared it with ViceHook {0}. ViceHook {1} is newer and may already have some of this.", "A loja comparou com o ViceHook {0}. O ViceHook {1} é mais novo e já pode ter parte disso.") \
    T(OneMod, "1 mod", "1 mod") \
    T(CategoryWord, "Category", "Categoria") \
    T(AnyCategory, "All", "Todas") \
    T(SortWord, "Sort by", "Ordem") \
    T(MadeForWord, "Made for", "Feitos para") \
    T(NeedsNeither, "Needs neither", "Não precisam de nenhum") \
    T(FiltersWord, "Filters", "Filtros") \
    T(Multiplayer, "Multiplayer", "Multijogador") \
    T(Coop, "Co-op", "Cooperativo") \
    T(Trainers, "Trainers", "Trainers") \
    T(Weapons, "Weapons", "Armas") \
    T(Alone, "Needs no other mod", "Não precisa de outro mod") \
    T(NoAdult, "Hide 18+", "Ocultar 18+") \
    T(Unreviewed, "Not reviewed", "Não revisados") \
    T(UnreviewedOne, "Not reviewed", "Não revisado") \
    T(HideUnreviewed, "Hide not reviewed", "Ocultar não revisados") \
    T(FromGitHub, "More from GitHub", "Mais do GitHub") \
    T(FromGitHubBody, "Found automatically. Nobody has reviewed these.", "Encontrados automaticamente. Ninguém revisou estes.") \
    T(UnreviewedNote, "Nobody has reviewed this mod. It isn't in aVIary's list.", "Ninguém revisou este mod. Ele não está na lista do aVIary.") \
    T(Experimental, "Experimental", "Experimental") \
    T(CarsNote, "Add-on cars are experimental. The store puts them in place, but on some ports they may not show up in the game yet.", "Os carros add-on são experimentais. A loja os coloca no lugar certo, mas em alguns ports eles ainda podem não aparecer no jogo.") \
    T(UnreviewedAlong, "{0} isn't in aVIary's list, so nobody has reviewed it.", "{0} não está na lista do aVIary, então ninguém revisou.") \
    T(CarsMove, "Autoport adds these cars from now on, instead of s21carloader: {0}.", "O Autoport passa a adicionar estes carros, no lugar do s21carloader: {0}.") \
    T(CarsOne, "s21carloader is turned off, because only one of the two can add cars.", "O s21carloader é desativado, porque só um dos dois pode adicionar carros.") \
    T(CarsStop, "These cars stop with it: {0}.", "Estes carros param junto com ele: {0}.") \
    T(CarToVise, "With your VISE, Autoport can add this car to the game.", "Com o seu VISE, o Autoport pode adicionar este carro ao jogo.") \
    T(CarFromVise, "This car was set up for VISE, and it isn't on. Without it, s21carloader can add the car.", "Este carro foi preparado para o VISE, que não está ligado. Sem ele, o s21carloader pode adicionar o carro.") \
    T(CarUse, "Use {0}", "Usar o {0}") \
    T(ProgramNote, "A program comes with this mod: {0}. The store never opens it, but the mod does. Take extra care, and install it only if you trust its author.", "Este mod vem com um programa: {0}. A loja nunca abre esse programa, mas o mod abre. Tenha um cuidado extra e só instale se você confia no autor.") \
    T(UnreviewedAsk, "Nobody has reviewed this mod. The store found it on GitHub and worked out by itself where its files go. Install it only if you trust its author, {0}.", "Ninguém revisou este mod. A loja o encontrou no GitHub e descobriu sozinha onde ficam os arquivos. Instale só se você confia no autor, {0}.") \
    T(OfferTitle, "{0} more mods from GitHub", "Mais {0} mods do GitHub") \
    T(OfferBody, "The store finds these by itself, and nobody has reviewed them. You can hide them again in Settings.", "A loja encontra estes sozinha, e ninguém revisou. Você pode ocultar de novo em Configurações.") \
    T(OfferFound, "Unreviewed mods for this search: {0}", "Mods não revisados para esta busca: {0}") \
    T(NothingReviewed, "Nothing in aVIary's list.", "Nada na lista do aVIary.") \
    T(ShowThem, "Show", "Mostrar") \
    T(Settings, "Settings", "Configurações") \
    T(SettingsMods, "Mods", "Mods") \
    T(SettingsStore, "Store", "Loja") \
    T(SettingsAbout, "About", "Sobre") \
    T(SetUnreviewed, "Show mods that nobody has reviewed", "Mostrar mods que ninguém revisou") \
    T(SetUnreviewedAbout, "Found on GitHub, and not in aVIary's list. The store asks before it installs one.", "Encontrados no GitHub, fora da lista do aVIary. A loja pergunta antes de instalar um.") \
    T(SetAdult, "Hide 18+ mods", "Ocultar mods 18+") \
    T(SetAdultAbout, "In all lists and in Search. The ones you installed stay in Installed.", "Em todas as listas e na busca. Os que você instalou continuam em Instalados.") \
    T(SetLanguage, "Language", "Idioma") \
    T(SetLanguageAbout, "Descriptions of mods stay as their authors wrote them.", "As descrições dos mods ficam como os autores escreveram.") \
    T(Automatic, "Automatic", "Automático") \
    T(SetKey, "Key that opens the store", "Tecla que abre a loja") \
    T(SetKeyAbout, "Works while the game is paused. Many mods use the F keys.", "Funciona com o jogo pausado. Muitos mods usam as teclas F.") \
    T(NoKey, "None", "Nenhuma") \
    T(SetLook, "Look for new versions of the store", "Procurar versões novas da loja") \
    T(SetLookAbout, "At most once a day, when you open it.", "No máximo uma vez por dia, quando você abre a loja.") \
    T(SetAlone, "Update the store without asking", "Atualizar a loja sem perguntar") \
    T(SetAloneAbout, "The new version is used from the next start of the game.", "A versão nova passa a valer quando o jogo abrir de novo.") \
    T(SetPictures, "Saved pictures", "Imagens guardadas") \
    T(SetPicturesAbout, "{0}. They are downloaded again when needed.", "{0}. São baixadas de novo quando for preciso.") \
    T(SetVersion, "Mod Store " MODSTORE_VERSION, "Mod Store " MODSTORE_VERSION) \
    T(Space, "Space", "Espaço") \
    T(Clear, "Clear", "Limpar") \
    T(Done, "Done", "Pronto") \
    T(Install, "Install", "Instalar") \
    T(InstallSize, "Install ({0})", "Instalar ({0})") \
    T(Cancel, "Cancel", "Cancelar") \
    T(Remove, "Remove", "Remover") \
    T(Replace, "Replace", "Substituir") \
    T(Retry, "Try again", "Tentar de novo") \
    T(InstalledWord, "Installed", "Instalado") \
    T(RestartToUse, "Restart the game to use it", "Reinicie o jogo para usar") \
    T(RestartToDrop, "Removed. It stops when you restart the game", "Removido. Ele para quando você reiniciar o jogo") \
    T(RestartFor, "Restart the game to apply your changes: {0}", "Reinicie o jogo para aplicar suas mudanças: {0}") \
    T(Waiting, "Waiting", "Na fila") \
    T(DownloadingNow, "Downloading {0}", "Baixando {0}") \
    T(InstallingNow, "Installing {0}", "Instalando {0}") \
    T(IsByHand, "You have this mod, installed by hand. If you replace it, the store keeps it up to date from then on.", "Você já tem este mod, instalado à mão. Se você substituir, a loja passa a cuidar das atualizações dele.") \
    T(ReplaceWith, "Replace with {0} ({1})", "Substituir pela {0} ({1})") \
    T(AskAdopt, "Replace your {0}?", "Substituir o seu {0}?") \
    T(AdoptBody, "The store's version {0} takes the place of the one you installed by hand. From then on you update, disable and remove it here.", "A versão {0} da loja entra no lugar da que você instalou à mão. A partir daí você atualiza, desativa e remove por aqui.") \
    T(AdoptFrom, "Yours is version {0}.", "A sua é a versão {0}.") \
    T(AdoptNewer, "Yours is version {0}, newer than the one in the store. You would go back to {1}.", "A sua é a versão {0}, mais nova que a da loja. Você voltaria para a {1}.") \
    T(AdoptKeeps, "Your .ini settings stay. The files that are replaced are kept in ModStore\\backup.", "Suas configurações em .ini ficam como estão. Os arquivos trocados ficam guardados em ModStore\\backup.") \
    T(Adopt, "Let the store manage it", "Passar para a loja") \
    T(AskInstall, "Install {0}?", "Instalar {0}?") \
    T(AlsoInstalls, "It needs these mods, which are installed too: {0}.", "Ele precisa destes mods, que também serão instalados: {0}.") \
    T(NeedsByHand, "You already have these, installed by hand. Check that they are at least this new: {0}.", "Você já tem estes, instalados à mão. Confira se são pelo menos desta versão: {0}.") \
    T(ClashesWith, "It doesn't go well with a mod you have: {0}.", "Ele não combina com um mod que você tem: {0}.") \
    T(AskReplace, "Replace files you already have?", "Substituir arquivos que você já tem?") \
    T(ReplaceBody, "These files are already there and weren't put there by the store: {0}. Copies are kept in ModStore\\backup.", "Estes arquivos já estão lá e não foram colocados pela loja: {0}. Cópias ficam em ModStore\\backup.") \
    T(AndMore, "{0} and {1} more", "{0} e mais {1}") \
    T(AskRemove, "Remove {0}?", "Remover {0}?") \
    T(NeededBy, "These mods need it and will stop working: {0}.", "Estes mods precisam dele e vão parar de funcionar: {0}.") \
    T(RemoveBody, "Its files are deleted. You can install it again at any time.", "Os arquivos dele são apagados. Você pode instalar de novo quando quiser.") \
    T(KeepsSettings, "Settings you changed are kept.", "As configurações que você mudou são mantidas.") \
    T(ErrorTitle, "That didn't work.", "Não deu certo.") \
    T(ErrorDownload, "The download didn't work. Check your internet connection.", "O download falhou. Verifique sua conexão com a internet.") \
    T(ErrorFingerprint, "The file isn't the one that was checked for the list, so it wasn't installed. The author may have just changed it; try again later.", "O arquivo não é o que foi verificado para a lista, por isso não foi instalado. O autor pode ter acabado de mudá-lo; tente mais tarde.") \
    T(ErrorSpace, "There isn't enough free space on the disk.", "Não há espaço livre suficiente no disco.") \
    T(ErrorWrite, "The files couldn't be written to the mods folder.", "Não foi possível gravar os arquivos na pasta mods.") \
    T(OlderBody, "For now you can use the version before it: {0}. The store offers the next one once it is in the list.", "Por enquanto, você pode usar a versão anterior: {0}. A loja oferece a próxima quando ela entrar na lista.") \
    T(InstallVersion, "Install {0} ({1})", "Instalar a {0} ({1})") \
    T(InstallWith, "Install with {0}", "Instalar com {0}") \
    T(ErrorDirect, "This version isn't put together as expected. The store goes back to the one in aVIary's list.", "Esta versão não está organizada como esperado. A loja volta para a da lista do aVIary.") \
    T(ErrorPackage, "The download isn't put together the way the list says.", "O pacote baixado não está organizado como a lista diz.") \
    T(ErrorUnpack, "The download couldn't be unpacked.", "Não foi possível descompactar o arquivo baixado.") \
    T(ErrorPlace, "There is a folder where this file should go: {0}", "Existe uma pasta onde este arquivo deveria ficar: {0}") \
    T(ErrorShared, "{0} already uses a different version of {1}.", "{0} já usa uma versão diferente de {1}.") \
    T(Broken, "Renamed or deleted outside the store. Remove it and install it again to repair it.", "Renomeado ou apagado fora da loja. Remova e instale de novo para consertar.") \
    T(Update, "Update", "Atualizar") \
    T(UpdateTo, "Update to {0} ({1})", "Atualizar para {0} ({1})") \
    T(AskUpdate, "Update {0}?", "Atualizar {0}?") \
    T(UpdateAll, "Update all ({0})", "Atualizar todos ({0})") \
    T(UpdateReady, "Version {0} is out", "Saiu a versão {0}") \
    T(UpdateDirect, "Version {0} is out, straight from its author", "Saiu a versão {0}, direto do autor") \
    T(Direct, "{0} comes straight from its author. aVIary hasn't checked this version yet.", "O {0} vem direto do autor. O aVIary ainda não conferiu esta versão.") \
    T(SelfOut, "Mod Store {0} is out", "Mod Store {0} disponível") \
    T(SelfReady, "Mod Store {0} is ready", "Mod Store {0} pronta") \
    T(SelfRestart, "It is installed. Restart the game to use it.", "Já está instalada. Reinicie o jogo para usar.") \
    T(SelfFailed, "The update didn't work, and nothing was changed. Try again later.", "A atualização não deu certo e nada foi mudado. Tente de novo mais tarde.") \
    T(SelfAlone, "From now on, update without asking", "De agora em diante, atualizar sem perguntar") \
    T(NotNow, "Not now", "Agora não") \
    T(GoBack, "Go back to {0}", "Voltar para a {0}") \
    T(AskGoBack, "Go back to {0} {1}?", "Voltar para {0} {1}?") \
    T(GoBackBody, "Your settings are kept. The store won't offer version {0} again, only the ones after it.", "Suas configurações são mantidas. A loja não vai mais oferecer a versão {0}, só as que vierem depois.") \
    T(HasVersion, "You have {0}", "Você tem a {0}") \
    T(InstalledTab, "Installed", "Instalados") \
    T(Enable, "Enable", "Ativar") \
    T(Disable, "Disable", "Desativar") \
    T(DisabledWord, "Disabled", "Desativado") \
    T(RestartApplies, "Restart the game to apply this", "Reinicie o jogo para aplicar") \
    T(ApplyNow, "Use without restarting", "Usar sem reiniciar") \
    T(ApplyAll, "Apply without restarting ({0})", "Aplicar sem reiniciar ({0})") \
    T(ApplyBody, "ViceHook loads all of its mods again, so what they are doing in the game starts over.", "O ViceHook carrega todos os mods dele de novo, então o que eles estiverem fazendo no jogo recomeça.") \
    T(ApplyAsked, "Applied when you go back to the game", "Aplicado quando você voltar ao jogo") \
    T(ApplyReady, "Changes ready to apply: {0}. See Installed", "Mudanças prontas para aplicar: {0}. Veja em Instalados") \
    T(NothingInstalled, "No mods yet", "Nenhum mod ainda") \
    T(NothingInstalledBody, "The mods you install show up here.", "Os mods que você instalar aparecem aqui.") \
    T(ByHandTitle, "Installed by hand", "Instalados à mão") \
    T(ByHandBody, "These were in your mods folder already. The store never changes them unless you ask.", "Estes já estavam na sua pasta mods. A loja nunca mexe neles sem você pedir.") \
    T(MaybeIs, "Looks like {0}", "Parece ser {0}") \
    T(CameAlong, "Installed because another mod needs it", "Instalado porque outro mod precisa") \
    T(NotForStore, "The store can't install its current version", "A loja não consegue instalar a versão atual") \
    T(NotListed, "No longer in the list", "Não está mais na lista") \
    T(AskDisable, "Disable {0}?", "Desativar {0}?") \
    T(DisableByHand, "The store didn't install this file. It is renamed to {0}.disabled, and you can enable it again here.", "A loja não instalou este arquivo. Ele será renomeado para {0}.disabled, e você pode ativá-lo de novo aqui.") \
    T(AlsoEnables, "These mods it needs are disabled and will be enabled: {0}.", "Estes mods de que ele precisa estão desativados e serão ativados: {0}.") \
    T(ErrorBoth, "There are two different files, {0} and {1}. Delete the one you don't want.", "Existem dois arquivos diferentes, {0} e {1}. Apague o que você não quer.") \
    T(ErrorSharedOff, "It shares a file with {0}, so it can't be disabled on its own.", "Ele usa um arquivo em comum com {0}, então não pode ser desativado sozinho.") \
    T(ErrorInUse, "{0} is in use. Close other programs that may use it, or try again after restarting the game.", "{0} está em uso. Feche outros programas que possam estar usando o arquivo, ou tente de novo depois de reiniciar o jogo.")

enum class S {
#define T(name, en, pt) name,
    MODSTORE_TEXTS(T)
#undef T
    Count
};
const char* tr(S text);
std::string tr(S text, std::initializer_list<std::string> values);   // {0}, {1}... are replaced
}
