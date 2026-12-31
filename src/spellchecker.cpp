#include "spellchecker.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextStream>
#include <QTimer>

#ifdef MUISTIO_HAVE_HUNSPELL
#include <hunspell.hxx>
#endif
#ifdef MUISTIO_HAVE_VOIKKO
#include <libvoikko/voikko.h>
#endif

SpellChecker *SpellChecker::s_instance = nullptr;

struct SpellChecker::Engine {
    QString code;
    QString name;
    QString engine;
    virtual ~Engine() = default;
    virtual bool spell(const QString &word) = 0;
    virtual QStringList suggest(const QString &word) = 0;
};

namespace {

QString languageName(const QString &code)
{
    const QLocale l(code);
    if (l.language() == QLocale::C)
        return code;
    QString name = l.nativeLanguageName();
    if (!name.isEmpty())
        name[0] = name[0].toUpper();
    return name;
}

} // namespace

#ifdef MUISTIO_HAVE_HUNSPELL
struct SpellChecker::HunspellEngine : SpellChecker::Engine {
    std::unique_ptr<Hunspell> h;
    QStringEncoder enc;
    QStringDecoder dec;
    bool utf8 = true;

    std::string encode(const QString &w)
    {
        if (utf8)
            return w.toStdString();
        const QByteArray b = enc.encode(w);
        return std::string(b.constData(), size_t(b.size()));
    }
    QString decode(const std::string &s)
    {
        if (utf8)
            return QString::fromStdString(s);
        return dec.decode(QByteArray::fromStdString(s));
    }
    bool spell(const QString &word) override { return h->spell(encode(word)); }
    QStringList suggest(const QString &word) override
    {
        QStringList out;
        for (const std::string &s : h->suggest(encode(word)))
            out << decode(s);
        return out;
    }
};
#endif

#ifdef MUISTIO_HAVE_VOIKKO
struct SpellChecker::VoikkoEngine : SpellChecker::Engine {
    VoikkoHandle *v = nullptr;
    ~VoikkoEngine() override
    {
        if (v)
            voikkoTerminate(v);
    }
    bool spell(const QString &word) override
    {
        return voikkoSpellCstr(v, word.toUtf8().constData()) == VOIKKO_SPELL_OK;
    }
    QStringList suggest(const QString &word) override
    {
        QStringList out;
        if (char **list = voikkoSuggestCstr(v, word.toUtf8().constData())) {
            for (char **p = list; *p; ++p)
                out << QString::fromUtf8(*p);
            voikkoFreeCstrArray(list);
        }
        return out;
    }
};
#endif

SpellChecker::SpellChecker(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    QSettings s(QStringLiteral("Muistio"), QStringLiteral("Muistio"));
    m_enabled = s.value(QStringLiteral("spellCheck"), true).toBool();
    if (s.contains(QStringLiteral("spellLanguages"))) {
        m_languages = s.value(QStringLiteral("spellLanguages")).toStringList();
    } else {
        // first run: English, plus the system language if there's a dictionary for it
        const QString sys = QLocale::system().name(); // e.g. fi_FI
        m_languages << QStringLiteral("en_US");
        for (const QVariant &v : availableLanguages()) {
            const QString code = v.toMap().value(QStringLiteral("code")).toString();
            if (code != QLatin1String("en_US") && (code == sys || code == sys.section(QLatin1Char('_'), 0, 0)))
                m_languages << code;
        }
    }
    loadEngines();
    loadPersonal();
    // picks up edits to the word list made in another editor
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &file) {
        loadPersonal();
        m_cache.clear();
        if (!m_watcher.files().contains(file) && QFileInfo::exists(file))
            m_watcher.addPath(file); // saved by replacing the file
        emit changed();
    });
    if (QFileInfo::exists(dictionaryFile()))
        m_watcher.addPath(dictionaryFile());
}

SpellChecker::~SpellChecker()
{
    if (m_loader) {
        m_loader->disconnect(this);
        m_loader->wait();
    }
    if (s_instance == this)
        s_instance = nullptr;
}

bool SpellChecker::available() const
{
#if defined(MUISTIO_HAVE_HUNSPELL) || defined(MUISTIO_HAVE_VOIKKO)
    return true;
#else
    return false;
#endif
}

void SpellChecker::setEnabled(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    QSettings(QStringLiteral("Muistio"), QStringLiteral("Muistio")).setValue(QStringLiteral("spellCheck"), on);
    loadEngines(); // nothing is kept in memory while it's off
    emit changed();
}

void SpellChecker::setLanguages(const QStringList &codes)
{
    if (codes == m_languages)
        return;
    m_languages = codes;
    QSettings(QStringLiteral("Muistio"), QStringLiteral("Muistio")).setValue(QStringLiteral("spellLanguages"), codes);
    loadEngines();
    emit changed();
}

// where Hunspell dictionaries live: the system's data folders (on NixOS they're
// only known from XDG_DATA_DIRS), then the usual places
static QStringList hunspellDirs()
{
    QStringList dirs = qEnvironmentVariable("DICPATH").split(QLatin1Char(':'), Qt::SkipEmptyParts);
    QStringList data = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    data << QStringLiteral("/usr/share") << QStringLiteral("/usr/local/share");
    for (const QString &d : std::as_const(data))
        dirs << d + QStringLiteral("/hunspell") << d + QStringLiteral("/myspell") << d + QStringLiteral("/myspell/dicts");
    dirs.removeDuplicates();
    return dirs;
}

QVariantList SpellChecker::availableLanguages() const
{
    QVariantList out;
    QSet<QString> seen;
#ifdef MUISTIO_HAVE_VOIKKO
    if (char **langs = voikkoListSupportedSpellingLanguages(nullptr)) {
        for (char **p = langs; *p; ++p) {
            const QString code = QString::fromUtf8(*p);
            if (seen.contains(code))
                continue;
            seen.insert(code);
            out << QVariantMap{{"code", code}, {"name", languageName(code)}, {"engine", "Voikko"}};
        }
        voikkoFreeCstrArray(langs);
    }
#endif
#ifdef MUISTIO_HAVE_HUNSPELL
    for (const QString &dir : hunspellDirs()) {
        const QFileInfoList dics = QDir(dir).entryInfoList({QStringLiteral("*.dic")}, QDir::Files);
        for (const QFileInfo &fi : dics) {
            const QString code = fi.completeBaseName();
            // hyphenation patterns and the like share the folder
            if (code.startsWith(QLatin1String("hyph")) || code.startsWith(QLatin1String("th_")))
                continue;
            if (seen.contains(code) || !QFileInfo::exists(fi.absolutePath() + QLatin1Char('/') + code + QStringLiteral(".aff")))
                continue;
            // Finnish is Voikko's
            if (code.startsWith(QLatin1String("fi")) && seen.contains(QStringLiteral("fi")))
                continue;
            seen.insert(code);
            out << QVariantMap{{"code", code}, {"name", languageName(code)}, {"engine", "Hunspell"}};
        }
    }
#endif
    // two dictionaries with the same name (de_DE, de_AT): add the region
    for (int i = 0; i < out.size(); ++i) {
        QVariantMap m = out[i].toMap();
        bool clash = false;
        for (int j = 0; j < out.size(); ++j)
            if (j != i && out[j].toMap().value("name") == m.value("name"))
                clash = true;
        if (clash) {
            const QLocale l(m.value("code").toString());
            m.insert("name", m.value("name").toString() + QStringLiteral(" (") + l.nativeTerritoryName() + QLatin1Char(')'));
            out[i] = m;
        }
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("name").toString().localeAwareCompare(b.toMap().value("name").toString()) < 0;
    });
    return out;
}

void SpellChecker::loadEngines()
{
    m_engines.clear();
    m_cache.clear();
    if (m_loader) // an earlier choice of languages, no longer wanted
        m_loader->disconnect(this);
    m_loader = nullptr;
    if (!m_enabled || m_languages.isEmpty())
        return;
    auto made = std::make_shared<Engines>();
    QThread *t = QThread::create([made, languages = m_languages] { *made = makeEngines(languages); });
    m_loader = t;
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    connect(t, &QThread::finished, this, [this, made] {
        m_loader = nullptr;
        m_engines = std::move(*made);
        m_cache.clear();
        emit changed();
    });
    t->start(QThread::LowPriority);
}

SpellChecker::Engines SpellChecker::makeEngines(const QStringList &languages)
{
    Engines engines;
    for (const QString &code : languages) {
#ifdef MUISTIO_HAVE_VOIKKO
        if (code == QLatin1String("fi") || code.startsWith(QLatin1String("fi_"))) {
            const char *err = nullptr;
            VoikkoHandle *v = voikkoInit(&err, "fi", nullptr);
            if (v) {
                auto e = std::make_unique<VoikkoEngine>();
                e->v = v;
                e->code = code;
                e->engine = QStringLiteral("Voikko");
                // accept words in any case the way people write them in notes
                voikkoSetBooleanOption(v, VOIKKO_OPT_ACCEPT_FIRST_UPPERCASE, 1);
                voikkoSetBooleanOption(v, VOIKKO_OPT_ACCEPT_ALL_UPPERCASE, 1);
                voikkoSetBooleanOption(v, VOIKKO_OPT_IGNORE_DOT, 1);
                engines.push_back(std::move(e));
                continue;
            }
        }
#endif
#ifdef MUISTIO_HAVE_HUNSPELL
        for (const QString &dir : hunspellDirs()) {
            const QString base = dir + QLatin1Char('/') + code;
            if (!QFileInfo::exists(base + QStringLiteral(".dic")) || !QFileInfo::exists(base + QStringLiteral(".aff")))
                continue;
            auto e = std::make_unique<HunspellEngine>();
            e->h = std::make_unique<Hunspell>(QFile::encodeName(base + QStringLiteral(".aff")).constData(),
                                              QFile::encodeName(base + QStringLiteral(".dic")).constData());
            const QString encoding = QString::fromStdString(e->h->get_dict_encoding());
            e->utf8 = encoding.compare(QLatin1String("UTF-8"), Qt::CaseInsensitive) == 0;
            if (!e->utf8) {
                const auto name = QStringConverter::encodingForName(encoding.toLatin1().constData());
                // ISO-8859-1 works; Qt has no codec for other old encodings
                if (!name)
                    break;
                e->enc = QStringEncoder(*name);
                e->dec = QStringDecoder(*name);
            }
            e->code = code;
            e->engine = QStringLiteral("Hunspell");
            engines.push_back(std::move(e));
            break;
        }
#endif
    }
    return engines;
}

QString SpellChecker::dictionaryFile() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + QStringLiteral("/Muistio/dictionary.txt");
}

void SpellChecker::loadPersonal()
{
    m_personal.clear();
    QFile f(dictionaryFile());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString w = in.readLine().trimmed();
        if (!w.isEmpty() && !w.startsWith(QLatin1Char('#')))
            m_personal.insert(w);
    }
}

void SpellChecker::savePersonal() const
{
    QDir().mkpath(QFileInfo(dictionaryFile()).absolutePath());
    QSaveFile f(dictionaryFile());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QStringList words(m_personal.cbegin(), m_personal.cend());
    words.sort(Qt::CaseInsensitive);
    f.write(QStringLiteral("# Muistio's personal dictionary: one word per line\n").toUtf8());
    f.write((words.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    f.commit();
    auto *self = const_cast<SpellChecker *>(this);
    self->m_watcher.blockSignals(true); // our own save isn't news
    if (!m_watcher.files().contains(dictionaryFile()))
        self->m_watcher.addPath(dictionaryFile());
    QTimer::singleShot(200, self, [self] { self->m_watcher.blockSignals(false); });
}

void SpellChecker::addToDictionary(const QString &word)
{
    const QString w = word.trimmed();
    if (w.isEmpty())
        return;
    m_personal.insert(w);
    m_cache.clear();
    savePersonal();
    emit changed();
}

void SpellChecker::removeFromDictionary(const QString &word)
{
    if (!m_personal.remove(word.trimmed()))
        return;
    m_cache.clear();
    savePersonal();
    emit changed();
}

void SpellChecker::ignore(const QString &word)
{
    m_ignored.insert(word);
    m_cache.clear();
    emit changed();
}

bool SpellChecker::checkOne(const QString &word) const
{
    if (m_personal.contains(word) || m_ignored.contains(word))
        return true;
    // a capitalised word in the personal list also covers it in lower case
    if (word.size() > 1 && word.at(0).isUpper()) {
        QString lower = word;
        lower[0] = lower[0].toLower();
        if (m_personal.contains(lower))
            return true;
    }
    for (const auto &e : m_engines)
        if (e->spell(word))
            return true;
    return false;
}

bool SpellChecker::isCorrect(const QString &word) const
{
    if (!active() || word.isEmpty())
        return true;
    const auto it = m_cache.constFind(word);
    if (it != m_cache.constEnd())
        return it.value();
    QString w = word;
    // curly apostrophes, as typed by some keyboards: dictionaries use '
    w.replace(QChar(0x2019), QLatin1Char('\''));
    bool ok = checkOne(w);
    // compounds: "Linux-sovellus", "well-known" pass if every part does
    if (!ok && w.contains(QLatin1Char('-'))) {
        ok = true;
        for (const QString &part : w.split(QLatin1Char('-'), Qt::SkipEmptyParts))
            if (!checkOne(part)) {
                ok = false;
                break;
            }
    }
    m_cache.insert(word, ok);
    return ok;
}

QStringList SpellChecker::suggestions(const QString &word, int max) const
{
    // take turns between languages, so a Finnish word gets Finnish suggestions
    // even when English is checked first
    std::vector<QStringList> lists;
    for (const auto &e : m_engines)
        lists.push_back(e->suggest(word));
    QStringList out;
    for (int i = 0; out.size() < max; ++i) {
        bool any = false;
        for (const QStringList &l : lists) {
            if (i >= l.size())
                continue;
            any = true;
            if (!out.contains(l.at(i)) && out.size() < max)
                out << l.at(i);
        }
        if (!any)
            break;
    }
    return out;
}
