#include "ui/Language.h"

#include <QCoreApplication>
#include <QTranslator>

namespace wb {
namespace {

/// The translator for every language but English. The table is the whole
/// mechanism: no .qm file and no Linguist tools are needed to build or run the
/// app, and a string the table does not carry stays in the source language
/// instead of disappearing.
class TableTranslator : public QTranslator {
public:
    TableTranslator(Language language, QObject* parent) : QTranslator(parent), language_(language) {}

    QString translate(const char* context, const char* sourceText, const char* disambiguation,
                      int n) const override
    {
        // The table is keyed by the English text alone. No two strings in this
        // app need the same English words to mean different things, so the
        // context and the disambiguation are not part of the key.
        Q_UNUSED(disambiguation);
        if (language_ != Language::Spanish || !sourceText) return {};
        return spanishText(context, QString::fromUtf8(sourceText), n);
    }

    bool isEmpty() const override { return false; }

private:
    Language language_;
};

QTranslator* installed = nullptr;
Language installedLanguage_ = Language::English;

}  // namespace

QVector<Language> availableLanguages()
{
    return {Language::English, Language::Spanish};
}

QString languageKey(Language language)
{
    switch (language) {
        case Language::English: return QStringLiteral("en");
        case Language::Spanish: return QStringLiteral("es");
    }
    return QStringLiteral("en");
}

Language languageFromKey(const QString& key)
{
    for (Language language : availableLanguages()) {
        if (languageKey(language) == key) return language;
    }
    return Language::English;
}

QString languageName(Language language)
{
    switch (language) {
        case Language::English: return QStringLiteral("English");
        case Language::Spanish: return QStringLiteral("Español");
    }
    return QStringLiteral("English");
}

QTranslator* createTranslator(Language language)
{
    if (language == Language::English) return nullptr;
    return new TableTranslator(language, nullptr);
}

void installLanguage(Language language)
{
    if (installed) {
        QCoreApplication::removeTranslator(installed);
        delete installed;
        installed = nullptr;
    }
    installedLanguage_ = language;

    QTranslator* translator = createTranslator(language);
    if (!translator) return;
    if (QCoreApplication::installTranslator(translator))
        installed = translator;
    else
        delete translator;
}

Language installedLanguage()
{
    return installedLanguage_;
}

}  // namespace wb
