#pragma once

#include <QString>
#include <QVector>

class QTranslator;

namespace wb {

/// The languages the interface is written in. English is the source: every
/// string in the code is English, and the other languages are tables that map
/// that English to their own text. `tr()` in a widget asks the installed
/// translator first, so a table entry is all a new language needs.
enum class Language {
    English,
    Spanish,
};

/// The languages the Preferences dialog offers, in the order it lists them.
QVector<Language> availableLanguages();

/// The key a language is stored under in QSettings ("en", "es"). English is
/// "en" so a settings file with no language reads as English.
QString languageKey(Language language);

/// The language a stored key names; English for anything unrecognised, so a
/// damaged or older settings file still starts.
Language languageFromKey(const QString& key);

/// The language's own name, in its own language ("English", "Español"). A
/// language picker shows each name as its speakers write it, never translated.
QString languageName(Language language);

/// A translator for the language, owned by the caller, or nullptr when the
/// language needs none (English is the source text).
QTranslator* createTranslator(Language language);

/// Installs the language as the application's translation, replacing any
/// previous one. Qt consults the translator when a widget is constructed, so
/// this has to run before the first widget exists; a running window keeps the
/// text it was built with.
void installLanguage(Language language);

/// The language installed by the last call to installLanguage.
Language installedLanguage();

/// The table behind the Spanish translation: `source` is the English string as
/// it is written in the code, `text` its Spanish, and `plural` the form used
/// for a count other than one when the source contains `%n`. Empty when the
/// table has no entry, which leaves the English in place. `context` is the
/// `tr()` context, which only matters where the same English means different
/// things in two places.
QString spanishText(const char* context, const QString& source, int n);

}  // namespace wb
