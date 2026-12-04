# Installer et tester Drumkit Organizer

Version de test (étape 1). Le plugin ne fait encore rien d'autre que s'ouvrir :
le but est de vérifier qu'il s'installe et apparaît dans Ableton Live.

## 1. Télécharger

1. Sur GitHub, ouvrir l'onglet **Actions** du dépôt, puis la dernière compilation réussie (coche verte).
2. En bas de la page, section **Artifacts** : télécharger `DrumkitOrganizer-Windows` ou `DrumkitOrganizer-Mac`.
3. Le fichier téléchargé est un zip qui contient un autre zip : dézipper les deux.

## 2. Installer sur Windows

1. Copier le dossier `Drumkit Organizer.vst3` dans `C:\Program Files\Common Files\VST3\`
   (Windows demande une confirmation administrateur : accepter).
2. Dans Ableton : **Options > Préférences** (ou **Réglages** selon la version) **> Plug-ins**, activer **Utiliser les dossiers système VST3**,
   puis cliquer sur **Réanalyser**.

## 3. Installer sur Mac

1. Copier `Drumkit Organizer.vst3` dans `~/Library/Audio/Plug-Ins/VST3/`
   et `Drumkit Organizer.component` dans `~/Library/Audio/Plug-Ins/Components/`.
   (Dans le Finder : menu **Aller > Aller au dossier…** et coller le chemin.)
2. Le plugin n'est pas signé par Apple, donc macOS le bloque. Ouvrir l'app **Terminal** et coller
   ces deux lignes, une seule fois :

   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Drumkit Organizer.vst3"
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"Drumkit Organizer.component"
   ```

3. Dans Ableton : **Live > Réglages** (ou **Préférences** selon la version) **> Plug-ins**, activer **Utiliser les Audio Units** et
   **Utiliser les dossiers système VST3**, puis cliquer sur **Réanalyser**.

## 4. Tester dans Ableton

1. Dans le navigateur d'Ableton, catégorie **Plug-ins** : trouver **Yann Pigeonneau > Drumkit Organizer**.
2. Le glisser sur n'importe quelle piste.
3. La fenêtre doit s'ouvrir avec le titre « Drumkit Organizer », le numéro de version
   et quatre onglets : Doublons, Tri, Journal, Réglages.
4. Vérifier que le son de la piste passe toujours normalement et que la fenêtre se redimensionne.

Ce qu'il faut me signaler : le plugin n'apparaît pas, Ableton affiche une erreur,
la fenêtre est vide ou mal affichée, ou le son est coupé. Une capture d'écran aide beaucoup.

## Version autonome (facultatif)

Le zip contient aussi une application (`Drumkit Organizer.exe` sur Windows,
`Drumkit Organizer.app` sur Mac) qui ouvre la même fenêtre sans Ableton.
Sur Mac, même commande `xattr -dr com.apple.quarantine` sur l'app si macOS la bloque.
