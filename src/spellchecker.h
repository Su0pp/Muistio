#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QThread>
#include <QVariantList>

#include <memory>
#include <vector>

// Spell checking for the editor. Uses Hunspell dictionaries (English and most
// other languages) and Voikko (Finnish), whichever were available when Muistio
// was built and are installed. A word is correct if any of the chosen
// languages accepts it, so notes can mix languages. Words you add go in
// ~/.config/Muistio/dictionary.txt, one per line.
class SpellChecker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QStringList languages READ languages WRITE setLanguages NOTIFY changed)
    Q_PROPERTY(int personalCount READ personalCount NOTIFY changed)

public:
    explicit SpellChecker(QObject *parent = nullptr);
    ~SpellChecker() override;

    static SpellChecker *instance() { return s_instance; }

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    // whether any spell checking engine was built in
    bool available() const;
    QStringList languages() const { return m_languages; }
    void setLanguages(const QStringList &codes);
    int personalCount() const { return int(m_personal.size()); }

    // [{code, name, engine}] of every dictionary found
    Q_INVOKABLE QVariantList availableLanguages() const;
    Q_INVOKABLE bool isCorrect(const QString &word) const;
    Q_INVOKABLE QStringList suggestions(const QString &word, int max = 6) const;
    Q_INVOKABLE void addToDictionary(const QString &word);
    Q_INVOKABLE void removeFromDictionary(const QString &word);
    Q_INVOKABLE void ignore(const QString &word); // for this session
    Q_INVOKABLE QString dictionaryFile() const;

    // whether there's anything to check against right now
    bool active() const { return m_enabled && !m_engines.empty(); }

signals:
    void changed();

private:
    struct Engine;
    struct HunspellEngine;
    struct VoikkoEngine;

    using Engines = std::vector<std::unique_ptr<Engine>>;
    static Engines makeEngines(const QStringList &languages);
    // reads the dictionaries in the background, which can take a while; until
    // they're there no word counts as wrong. changed() says when.
    void loadEngines();
    void loadPersonal();
    void savePersonal() const;
    bool checkOne(const QString &word) const;

    static SpellChecker *s_instance;
    bool m_enabled = true;
    QStringList m_languages;
    Engines m_engines;
    QThread *m_loader = nullptr;
    QSet<QString> m_personal;
    QSet<QString> m_ignored;
    mutable QHash<QString, bool> m_cache;
    QFileSystemWatcher m_watcher; // the word list, edited by hand
};
