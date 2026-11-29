#pragma once
#include <string>
#include <vector>

namespace dbha::text {

// Cleanup pipeline for everything spoken (template 14): the game's markup ({S}, {*N}, {*TC:a|b}, <QD_*>, <img>),
// control characters, whitespace. Button glyph images become words.
std::string Clean(const std::string& utf8);

// The mod's own strings: one keyed table per language in dbh_access\lang\<CODE>.txt ("key=value", UTF-8), codes
// are the game's (ENG, FRE, GER, ...). Built-in English is the fallback; a missing key logs a warning once.
void LoadLanguage(const std::string& gameCode);
const std::string& Language();
std::string Mod(const char* key);
bool Has(const std::string& key);  // the key exists in the current language or in English
// Mod(key) with "{1}", "{2}" … replaced by the arguments.
std::string Format(const char* key, const std::string& a1, const std::string& a2 = {}, const std::string& a3 = {});

// Format(key, n) with the singular variant "<key>_1" when n is 1 and the table has it ("1 meter", "1 clue"), else
// the language's plural-category variant "<key>_one/_two/_few/_many/_zero" when the table has it (RUS, POL, CZE, CRO,
// ARA), else the base key.
std::string Plural(const char* key, int n, const std::string& a2 = "");  // n is {1}, a2 is {2}
// "3 of 41" (a screen reader reads "3 / 41" as a fraction or a date).
std::string NofM(int i, int n);

// Readable form of an engine developer name: "slA3DExamineDeadCop01" -> "Examine Dead Cop 01". Drops the locator
// prefixes (sl, A3D) and the storey prefixes level designers use (RDC = ground floor, 1F = first floor: Todd's
// house); the scanner says the storey itself.
std::string DevName(const std::string& raw);

// Language code guessed from the Windows UI language until the game's own setting is located.
std::string GuessLanguageFromWindows();
// The game's text language from labels seen on the main menu ("CONTINUAR", "MATERIAL ADICIONAL"…); empty if none
// matches. Switches the mod's table when it differs from the current one.
std::string DetectFromMenuLabels(const std::vector<std::string>& labels);

}  // namespace dbha::text
