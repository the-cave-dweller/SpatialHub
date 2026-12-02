/* idioma.h — the interface language (v1.07). Texts are written in Spanish in the code and `tr()` swaps them for those of
   the chosen language (`idioma = en|es|fr|de|zh|ja|ru` in serve.conf; English if nothing is said). The table comes from
   tools/traducciones.py. */
#pragma once

#include <initializer_list>
#include <string>
#include <vector>

namespace idioma {

enum Lengua { EN = 0, ES, FR, DE, ZH, JA, RU, kLenguas };

/* "en", "es", ... and each language's name in its own language (English, Español, 中文...) */
const char *codigo(int l);
const char *nombre(int l);
/* -1 if the code is not that of any known language */
int deCodigo(const std::string &c);

int actual();
void poner(int l);
/* reads ODYSSEYVK_IDIOMA or, without it, `idioma =` from ~/.config/spatialhub/serve.conf, or (2.0) the desktop's (delEscritorio), and sets it */
int cargar();
/* what serve.conf says right now (to notice a change made from the panel) */
int leerDeConfig();
/* (2.0) the desktop's language, when it is one of ours (-1 if not): Plasma's own choice ([Translations] LANGUAGE in plasma-localerc), the
   session's, which any desktop sets (LANGUAGE, LC_ALL, LC_MESSAGES, LANG), or the system's (/etc/locale.conf). Rodolfo: «if the language is
   supported, follow the setting from kde at launch, then remember it», «the current de user might have, not only kde»: cargar() takes it
   when none was ever chosen, and writes it in serve.conf */
int delEscritorio();

/* the text in the current language; if the table lacks it, it comes out as it is (in Spanish) */
const char *tr(const char *es);
/* the same, replacing each `{}` with the next piece of data */
std::string trf(const char *es, std::initializer_list<std::string> datos);

/* the signs outside latin-1 used by language `l` (and the names of the seven languages, which the selector always
   draws): the glyph atlas loads them separately */
std::vector<unsigned> signosDe(int l);
/* the language's decimal mark: «1,5» in Spanish, French, German and Russian; «1.5» in English, Chinese and Japanese */
char decimal();
/* Chinese or Japanese: the CJK typeface is needed */
bool esCjk(int l);

}  // namespace idioma
