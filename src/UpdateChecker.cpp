#include "UpdateChecker.h"

namespace
{
    const juce::String latestReleaseUrl = "https://api.github.com/repos/Yann33320/Ableton-Drumkit-organizer/releases/latest";

   #if JUCE_MAC
    const juce::String platformAsset = "-Mac.zip";   // ex. DrumkitOrganizer-v1.0.0-Mac.zip
   #else
    const juce::String platformAsset = "-Windows.zip";   // ex. DrumkitOrganizer-v1.0.0-Windows.zip
   #endif

    auto requestOptions()
    {
        return juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                   .withExtraHeaders ("User-Agent: DrumkitOrganizer\r\nAccept: application/vnd.github+json")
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

UpdateChecker::UpdateChecker() : juce::Thread ("Drumkit Organizer update check") {}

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
    auto stream = juce::URL (latestReleaseUrl).createInputStream (requestOptions().withStatusCode (&statusCode));

    if (stream == nullptr || statusCode != 200)
    {
        // 404 : aucune version publiée pour l'instant.
        publish ({ State::failed, {}, statusCode == 404 ? juce::String::fromUTF8 ("Aucune version publiée")
                                                        : juce::String::fromUTF8 ("Impossible de joindre GitHub"), {} });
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
            if (const auto n = asset.getProperty ("name", {}).toString(); n.startsWith ("DrumkitOrganizer") && n.endsWith (platformAsset))
                assetUrl = asset.getProperty ("browser_download_url", {}).toString();

    if (assetUrl.isEmpty())
    {
        publish ({ State::failed, latest, "v" + latest + juce::String::fromUTF8 (" publiée sans fichier pour ce système"), {} });
        return;
    }

    assetName = "DrumkitOrganizer-v" + latest + platformAsset;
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
        publish ({ State::failed, {}, juce::String::fromUTF8 ("Échec du téléchargement"), {} });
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
