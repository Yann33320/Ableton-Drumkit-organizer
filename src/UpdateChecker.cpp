#include "UpdateChecker.h"

namespace
{
    // Dépôt actuel, puis son futur nom : GitHub redirige l'ancienne adresse après un renommage,
    // et la seconde sert si la redirection manque.
    const char* const releaseUrls[] = {
        "https://api.github.com/repos/Yann33320/Ableton-Drumkit-organizer/releases/latest",
        "https://api.github.com/repos/Yann33320/Twinless/releases/latest" };

   #if JUCE_MAC
    const juce::String platformAsset = "-Mac.zip";   // ex. Twinless-v2.8.0-Mac.zip
   #else
    const juce::String platformAsset = "-Windows.zip";   // ex. Twinless-v2.8.0-Windows.zip
   #endif

    auto requestOptions()
    {
        return juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                   .withExtraHeaders ("User-Agent: Twinless\r\nAccept: application/vnd.github+json")
                   .withConnectionTimeoutMs (10000)
                   .withNumRedirectsToFollow (5);
    }

    juce::Array<int> versionNumbers (juce::String v)
    {
        v = v.trim().trimCharactersAtStart ("vV");
        juce::Array<int> numbers;

        for (auto& part : juce::StringArray::fromTokens (v, ".", {}))
            numbers.add (part.getIntValue());

        while (numbers.size() < 3)
            numbers.add (0);

        return numbers;
    }
}

UpdateChecker::UpdateChecker() : juce::Thread ("Twinless update check") {}

UpdateChecker::~UpdateChecker()
{
    alive->store (false);
    stopThread (5000);
}

bool UpdateChecker::isNewer (const juce::String& candidate, const juce::String& current)
{
    const auto a = versionNumbers (candidate), b = versionNumbers (current);

    for (int i = 0; i < juce::jmax (a.size(), b.size()); ++i)
    {
        const auto x = a[i], y = b[i];   // Array::operator[] renvoie 0 hors limites

        if (x != y)
            return x > y;
    }

    return false;
}

void UpdateChecker::checkForUpdate()
{
    if (isThreadRunning())
        return;

    job = Job::check;
    publish ({ State::checking, {}, juce::String::fromUTF8 ("Vérification…"), {} });
    startThread();
}

void UpdateChecker::downloadUpdate()
{
    if (isThreadRunning() || assetUrl.isEmpty())
        return;

    job = Job::download;
    publish ({ State::downloading, {}, juce::String::fromUTF8 ("Téléchargement…"), {} });
    startThread();
}

void UpdateChecker::run()
{
    const auto current = job.exchange (Job::none);

    if (current == Job::check)    doCheck();
    if (current == Job::download) doDownload();
}

void UpdateChecker::doCheck()
{
    int statusCode = 0;
    std::unique_ptr<juce::InputStream> stream;

    for (auto* url : releaseUrls)
    {
        statusCode = 0;
        stream = juce::URL (url).createInputStream (requestOptions().withStatusCode (&statusCode));

        // Deuxième essai, plus patient (premier accès réseau lent, Wi-Fi qui se réveille…).
        if (stream == nullptr && ! threadShouldExit())
            stream = juce::URL (url).createInputStream (requestOptions().withConnectionTimeoutMs (25000).withStatusCode (&statusCode));

        if (stream != nullptr && statusCode == 200)
            break;
        if (statusCode != 404 || threadShouldExit())
            break;
    }

    if (stream == nullptr || statusCode != 200)
    {
        // Message précis, pour savoir d'où vient le problème.
        juce::String reason;
        if (stream == nullptr && statusCode == 0)
            reason = juce::String::fromUTF8 ("Impossible de joindre GitHub : pas de réponse (connexion Internet, pare-feu ou proxy ?)");
        else if (statusCode == 404)
            reason = juce::String::fromUTF8 ("Aucune version publiée (GitHub 404)");
        else if (statusCode == 403 || statusCode == 429)
            reason = juce::String::fromUTF8 ("GitHub limite les vérifications : réessayez dans une heure (code ") + juce::String (statusCode) + ")";
        else
            reason = juce::String::fromUTF8 ("GitHub a répondu avec une erreur (code ") + juce::String (statusCode) + ")";

        publish ({ State::failed, {}, reason, {} });
        return;
    }

    const auto json = juce::JSON::parse (stream->readEntireStreamAsString());
    const auto tag = json.getProperty ("tag_name", {}).toString();

    if (tag.isEmpty())
    {
        publish ({ State::failed, {}, juce::String::fromUTF8 ("Réponse de GitHub illisible"), {} });
        return;
    }

    const auto latest = tag.trimCharactersAtStart ("vV");

    if (! isNewer (latest, JucePlugin_VersionString))
    {
        publish ({ State::upToDate, latest, juce::String::fromUTF8 ("À jour"), {} });
        return;
    }

    assetUrl = {};

    if (auto* assets = json.getProperty ("assets", {}).getArray())
        for (auto& asset : *assets)
            if (const auto n = asset.getProperty ("name", {}).toString(); n.startsWith ("Twinless") && n.endsWith (platformAsset))
                assetUrl = asset.getProperty ("browser_download_url", {}).toString();

    if (assetUrl.isEmpty())
    {
        publish ({ State::failed, latest, "v" + latest + juce::String::fromUTF8 (" publiée sans fichier pour ce système"), {} });
        return;
    }

    assetName = "Twinless-v" + latest + platformAsset;
    publish ({ State::available, latest, "v" + latest + juce::String::fromUTF8 (" disponible"), {} });
}

void UpdateChecker::doDownload()
{
    auto downloads = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads");
    if (! downloads.isDirectory())
        downloads = juce::File::getSpecialLocation (juce::File::userDesktopDirectory);

    const auto target = downloads.getNonexistentChildFile (assetName.upToLastOccurrenceOf (".zip", false, false), ".zip");
    const auto partial = target.withFileExtension (".part");

    int statusCode = 0;
    auto in = juce::URL (assetUrl).createInputStream (requestOptions().withStatusCode (&statusCode));
    bool ok = in != nullptr && statusCode == 200;

    if (ok)
    {
        juce::FileOutputStream out (partial);
        ok = out.openedOk();

        juce::HeapBlock<char> buffer (64 * 1024);

        while (ok && ! in->isExhausted() && ! threadShouldExit())
        {
            const auto n = in->read (buffer, 64 * 1024);
            if (n < 0) { ok = false; break; }
            if (n == 0) break;
            ok = out.write (buffer, (size_t) n);
        }

        ok = ok && ! threadShouldExit() && out.getPosition() > 0;
        out.flush();
    }

    if (! ok || ! partial.moveFileTo (target))
    {
        partial.deleteFile();
        publish ({ State::failed, {}, juce::String::fromUTF8 ("Échec du téléchargement") + (statusCode != 0 && statusCode != 200 ? " (code " + juce::String (statusCode) + ")" : juce::String (" (pas de réponse)")), {} });
        return;
    }

    publish ({ State::downloaded, {}, juce::String::fromUTF8 ("Téléchargé : ") + target.getFileName(), target });
}

void UpdateChecker::publish (Status status)
{
    // Toujours livré sur le fil de l'interface, et jamais après la destruction.
    juce::MessageManager::callAsync ([this, flag = alive, status = std::move (status)]
    {
        if (flag->load() && onStatusChanged != nullptr)
            onStatusChanged (status);
    });
}
