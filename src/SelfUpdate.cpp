#include "SelfUpdate.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <shellapi.h>
#endif

namespace
{
    const juce::String productName ("Twinless");
    const juce::String legacyName ("Drumkit Organizer");   // nom jusqu'à la version 2.0

    // Le paquet (.vst3, .component, .app) qui contient le code en cours d'exécution,
    // ou l'exécutable autonome sous Windows. Vide si on ne le reconnaît pas.
    juce::File runningBundle()
    {
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        juce::File best;

        // On garde l'ancêtre le plus haut : sous Windows, le fichier binaire lui-même
        // s'appelle aussi « ….vst3 », à l'intérieur du dossier « ….vst3 ».
        for (auto f = exe; f.getFullPathName().isNotEmpty() && f != f.getParentDirectory(); f = f.getParentDirectory())
            if (f.hasFileExtension ("vst3;component;app"))
                best = f;

       #if JUCE_WINDOWS
        if (best == juce::File() && exe.hasFileExtension ("exe")
             && (exe.getFileNameWithoutExtension() == productName || exe.getFileNameWithoutExtension() == legacyName))
            best = exe;
       #endif
        return best;
    }

    void addUnique (juce::StringArray& list, const juce::File& f)
    {
        const auto path = f.getFullPathName();
        if (path.isNotEmpty() && ! list.contains (path, /*ignoreCase*/ true))
            list.add (path);
    }

    // Chaîne entre apostrophes, pour PowerShell (une apostrophe se double).
    juce::String psQuote (const juce::String& s)   { return "'" + s.replace ("'", "''") + "'"; }

    // Chaîne entre apostrophes, pour bash (une apostrophe devient '\'').
    juce::String shQuote (const juce::String& s)   { return "'" + s.replace ("'", "'\\''") + "'"; }

    // Les lignes des scripts contiennent des accents : chaque texte est lu comme de l'UTF-8.
    struct Lines
    {
        juce::StringArray a;
        void add (const char* text)          { a.add (juce::String::fromUTF8 (text)); }
        void add (const juce::String& text)  { a.add (text); }
        juce::String joinIntoString (const char* sep) const { return a.joinIntoString (sep); }
    };

    juce::String windowsScript (const juce::File& zip, const juce::String& version, const juce::StringArray& targets,
                                const juce::StringArray& legacy)
    {
        juce::StringArray quoted, oldQuoted;
        for (auto& t : targets)
            quoted.add (psQuote (t));
        for (auto& t : legacy)
            oldQuoted.add (psQuote (t));

        Lines l;
        l.add ("# Installation de la mise à jour de Twinless (écrit par le plugin).");
        l.add ("$ErrorActionPreference = 'Stop'");
        l.add ("$Host.UI.RawUI.WindowTitle = 'Twinless : mise à jour'");
        l.add ("$zip = " + psQuote (zip.getFullPathName()));
        l.add ("$targets = @(" + quoted.joinIntoString (", ") + ")");
        l.add ("$legacy = @(" + oldQuoted.joinIntoString (", ") + ")");
        l.add ("$work = Join-Path $env:TEMP ('dko-update-' + [guid]::NewGuid().ToString('N'))");
        l.add (juce::String::fromUTF8 ("Write-Host 'Mise à jour de Twinless vers la version ") + version.replace ("'", "") + "'");
        l.add ("Write-Host ''");
        l.add ("try {");
        l.add ("  $busy = { Get-Process | Where-Object { $_.ProcessName -like 'Ableton*' -or $_.ProcessName -eq 'Twinless' -or $_.ProcessName -eq 'Drumkit Organizer' } }");
        l.add ("  if (& $busy) { Write-Host 'Fermez Ableton Live (et Twinless). L''installation commence dès qu''ils sont fermés...' -ForegroundColor Yellow }");
        l.add ("  while (& $busy) { Start-Sleep -Seconds 1 }");
        l.add ("  Start-Sleep -Seconds 2");
        l.add ("  Expand-Archive -LiteralPath $zip -DestinationPath $work -Force");
        l.add ("  $inner = Get-ChildItem -LiteralPath $work -Recurse -Filter '*.zip' | Select-Object -First 1");
        l.add ("  if ($inner) { Expand-Archive -LiteralPath $inner.FullName -DestinationPath $work -Force }");
        l.add ("  foreach ($t in $targets) {");
        l.add ("    $name = Split-Path $t -Leaf");
        l.add ("    $isFolder = -not ($name -like '*.exe')");
        l.add ("    $src = Get-ChildItem -LiteralPath $work -Recurse -Filter $name | Where-Object { $_.PSIsContainer -eq $isFolder } | Select-Object -First 1");
        l.add ("    if (-not $src) { $src = Get-ChildItem -LiteralPath $work -Recurse -Filter ('*' + [IO.Path]::GetExtension($name)) | Where-Object { $_.PSIsContainer -eq $isFolder } | Select-Object -First 1 }");
        l.add ("    if (-not $src) { throw \"$name est introuvable dans le zip téléchargé.\" }");
        l.add ("    New-Item -ItemType Directory -Force -Path (Split-Path $t -Parent) | Out-Null");
        l.add ("    $old = $t + '.dko-old'");
        l.add ("    if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Recurse -Force }");
        l.add ("    if (Test-Path -LiteralPath $t) { Rename-Item -LiteralPath $t -NewName (Split-Path $old -Leaf) }");
        l.add ("    try { Copy-Item -LiteralPath $src.FullName -Destination $t -Recurse -Force }");
        l.add ("    catch { if (Test-Path -LiteralPath $t) { Remove-Item -LiteralPath $t -Recurse -Force }; if (Test-Path -LiteralPath $old) { Rename-Item -LiteralPath $old -NewName $name }; throw }");
        l.add ("    if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Recurse -Force }");
        l.add ("    Write-Host ('Installé : ' + $t)");
        l.add ("  }");
        l.add (juce::String::fromUTF8 ("  # Ancien nom (Drumkit Organizer) : retiré pour ne pas avoir deux fois le même plugin."));
        l.add ("  foreach ($t in $legacy) { if (Test-Path -LiteralPath $t) { Remove-Item -LiteralPath $t -Recurse -Force -ErrorAction SilentlyContinue; Write-Host ('Ancienne version retirée : ' + $t) } }");
        l.add ("  Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue");
        l.add ("  Write-Host ''");
        l.add ("  Write-Host 'Terminé. Vous pouvez rouvrir Ableton.' -ForegroundColor Green");
        l.add ("} catch {");
        l.add ("  Write-Host ''");
        l.add ("  Write-Host ('Échec : ' + $_.Exception.Message) -ForegroundColor Red");
        l.add ("  Write-Host 'L''ancienne version reste en place. Vous pouvez installer à la main avec le zip (voir le guide).'");
        l.add ("}");
        l.add ("Read-Host 'Appuyez sur Entrée pour fermer cette fenêtre'");
        return l.joinIntoString ("\r\n") + "\r\n";
    }

    juce::String macScript (const juce::File& zip, const juce::String& version, const juce::StringArray& targets,
                            const juce::StringArray& legacy)
    {
        juce::StringArray quoted, oldQuoted;
        for (auto& t : targets)
            quoted.add (shQuote (t));
        for (auto& t : legacy)
            oldQuoted.add (shQuote (t));

        Lines l;
        l.add ("#!/bin/bash");
        l.add ("# Installation de la mise à jour de Twinless (écrit par le plugin).");
        l.add ("clear");
        l.add ("ZIP=" + shQuote (zip.getFullPathName()));
        l.add ("TARGETS=(" + quoted.joinIntoString (" ") + ")");
        l.add ("LEGACY=(" + oldQuoted.joinIntoString (" ") + ")");
        l.add ("WORK=\"$(mktemp -d /tmp/dko-update.XXXXXX)\"");
        l.add ("fail() {");
        l.add ("  echo; echo \"Échec : $1\"");
        l.add ("  echo \"L'ancienne version reste en place. Vous pouvez installer à la main avec le zip (voir le guide).\"");
        l.add ("  read -r -p \"Appuyez sur Entrée pour fermer cette fenêtre\" _; exit 1");
        l.add ("}");
        l.add ("echo " + shQuote (juce::String::fromUTF8 ("Mise à jour de Twinless vers la version ") + version));
        l.add ("echo");
        l.add ("busy() { pgrep -xq Live || pgrep -xq Twinless || pgrep -xq 'Drumkit Organizer'; }");
        l.add ("busy && echo \"Fermez Ableton Live (et Twinless). L'installation commence dès qu'ils sont fermés...\"");
        l.add ("while busy; do sleep 1; done");
        l.add ("sleep 2");
        l.add ("[ -d \"$WORK\" ] || fail \"impossible de créer un dossier temporaire.\"");
        l.add ("ditto -x -k \"$ZIP\" \"$WORK/zip\" || fail \"le zip téléchargé est illisible.\"");
        l.add ("INNER=\"$(find \"$WORK/zip\" -name '*.zip' -print -quit)\"");
        l.add ("if [ -n \"$INNER\" ]; then ditto -x -k \"$INNER\" \"$WORK/zip\" || fail \"le zip téléchargé est illisible.\"; fi");
        l.add ("i=0");
        l.add ("for T in \"${TARGETS[@]}\"; do");
        l.add ("  i=$((i+1))");
        l.add ("  NAME=\"$(basename \"$T\")\"");
        l.add ("  SRC=\"$(find \"$WORK/zip\" -maxdepth 4 -name \"$NAME\" -print -quit)\"");
        l.add ("  [ -n \"$SRC\" ] || SRC=\"$(find \"$WORK/zip\" -maxdepth 4 -name \"*.${NAME##*.}\" -print -quit)\"");
        l.add ("  [ -n \"$SRC\" ] || fail \"$NAME est introuvable dans le zip téléchargé.\"");
        l.add ("  PARENT=\"$(dirname \"$T\")\"");
        l.add ("  mkdir -p \"$PARENT\" 2>/dev/null");
        l.add ("  SUDO=\"\"; [ -w \"$PARENT\" ] || { SUDO=\"sudo\"; echo \"Mot de passe de la session Mac demandé pour $PARENT :\"; }");
        l.add ("  mkdir -p \"$WORK/backup$i\"");
        l.add ("  if [ -e \"$T\" ]; then $SUDO mv \"$T\" \"$WORK/backup$i/\" || fail \"impossible de remplacer $T.\"; fi");
        l.add ("  if ! $SUDO ditto \"$SRC\" \"$T\"; then");
        l.add ("    [ -e \"$WORK/backup$i/$NAME\" ] && $SUDO mv \"$WORK/backup$i/$NAME\" \"$T\"");
        l.add ("    fail \"la copie vers $T a échoué.\"");
        l.add ("  fi");
        l.add ("  $SUDO xattr -dr com.apple.quarantine \"$T\" 2>/dev/null");
        l.add ("  echo \"Installé : $T\"");
        l.add ("done");
        l.add ("for T in \"${LEGACY[@]}\"; do");
        l.add ("  if [ -e \"$T\" ]; then SUDO=\"\"; [ -w \"$(dirname \"$T\")\" ] || SUDO=\"sudo\"; $SUDO rm -rf \"$T\" && echo \"Ancienne version retirée : $T\"; fi");
        l.add ("done");
        l.add ("rm -rf \"$WORK\" 2>/dev/null");
        l.add ("killall -9 AudioComponentRegistrar 2>/dev/null");
        l.add ("echo; echo \"Terminé. Vous pouvez rouvrir Ableton.\"");
        l.add ("read -r -p \"Appuyez sur Entrée pour fermer cette fenêtre\" _");
        return l.joinIntoString ("\n") + "\n";
    }
}

namespace SelfUpdate
{
    juce::StringArray installTargets()
    {
        juce::StringArray targets;
        const auto running = runningBundle();

       #if JUCE_WINDOWS
        const auto programFiles = juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory);
        addUnique (targets, programFiles.getChildFile ("Common Files/VST3").getChildFile (productName + ".vst3"));
       #elif JUCE_MAC
        const auto plugIns = juce::File ("~/Library/Audio/Plug-Ins");
        addUnique (targets, plugIns.getChildFile ("VST3").getChildFile (productName + ".vst3"));
        addUnique (targets, plugIns.getChildFile ("Components").getChildFile (productName + ".component"));
       #endif

        // L'exemplaire en cours d'utilisation, s'il est ailleurs (et porte déjà le nouveau nom).
        if (running.getFileNameWithoutExtension() == productName)
            addUnique (targets, running);
        return targets;
    }

    juce::StringArray legacyTargets()
    {
        juce::StringArray old;
        const auto running = runningBundle();

       #if JUCE_WINDOWS
        const auto programFiles = juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory);
        addUnique (old, programFiles.getChildFile ("Common Files/VST3").getChildFile (legacyName + ".vst3"));
       #elif JUCE_MAC
        const auto plugIns = juce::File ("~/Library/Audio/Plug-Ins");
        addUnique (old, plugIns.getChildFile ("VST3").getChildFile (legacyName + ".vst3"));
        addUnique (old, plugIns.getChildFile ("Components").getChildFile (legacyName + ".component"));
       #endif

        if (running.getFileNameWithoutExtension() == legacyName && running.hasFileExtension ("vst3;component"))
            addUnique (old, running);
        return old;
    }

    juce::String makeScript (const juce::File& zip, const juce::String& version)
    {
       #if JUCE_WINDOWS
        return windowsScript (zip, version, installTargets(), legacyTargets());
       #else
        return macScript (zip, version, installTargets(), legacyTargets());
       #endif
    }

    // Les deux versions du script sont aussi accessibles pour les tests, quel que soit le système.
    juce::String makeWindowsScript (const juce::File& zip, const juce::String& version, const juce::StringArray& targets,
                                    const juce::StringArray& legacy)
    {
        return windowsScript (zip, version, targets, legacy);
    }

    juce::String makeMacScript (const juce::File& zip, const juce::String& version, const juce::StringArray& targets,
                                const juce::StringArray& legacy)
    {
        return macScript (zip, version, targets, legacy);
    }

    bool launchInstaller (const juce::File& zip, const juce::String& version, juce::String& error)
    {
        if (! zip.existsAsFile())
        {
            error = juce::String::fromUTF8 ("Le fichier téléchargé a disparu. Relancez la vérification.");
            return false;
        }

        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("TwinlessUpdate");
        folder.createDirectory();

       #if JUCE_WINDOWS
        const auto script = folder.getChildFile ("installer-mise-a-jour.ps1");
        script.deleteFile();
        {
            juce::FileOutputStream out (script);
            if (! out.openedOk())
            {
                error = juce::String::fromUTF8 ("Impossible d'écrire le script d'installation.");
                return false;
            }
            // PowerShell 5 lit l'UTF-8 correctement seulement avec la marque BOM.
            out.writeByte ((char) 0xEF); out.writeByte ((char) 0xBB); out.writeByte ((char) 0xBF);
            out.writeText (makeScript (zip, version), false, false, nullptr);
        }

        const auto params = "-NoProfile -ExecutionPolicy Bypass -File \"" + script.getFullPathName() + "\"";
        const auto result = (INT_PTR) ShellExecuteW (nullptr, L"runas", L"powershell.exe", params.toWideCharPointer(), nullptr, SW_SHOWNORMAL);
        if (result <= 32)
        {
            error = juce::String::fromUTF8 ("L'installation n'a pas démarré (autorisation refusée ?). Vous pouvez réessayer.");
            return false;
        }
        return true;

       #elif JUCE_MAC
        const auto script = folder.getChildFile ("installer-mise-a-jour.command");
        if (! script.replaceWithText (makeScript (zip, version), false, false, "\n")
            || ! script.setExecutePermission (true))
        {
            error = juce::String::fromUTF8 ("Impossible d'écrire le script d'installation.");
            return false;
        }

        juce::ChildProcess open;
        if (! open.start (juce::StringArray { "open", "-a", "Terminal", script.getFullPathName() }) || ! open.waitForProcessToFinish (10000)
            || open.getExitCode() != 0)
        {
            error = juce::String::fromUTF8 ("Impossible d'ouvrir le Terminal pour installer.");
            return false;
        }
        return true;

       #else
        juce::ignoreUnused (version);
        error = juce::String::fromUTF8 ("L'installation automatique n'existe que sur Mac et Windows.");
        return false;
       #endif
    }
}
