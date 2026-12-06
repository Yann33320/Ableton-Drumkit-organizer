# Installer et tester Drumkit Organizer

Version de test 0.2.0 : choix des dossiers, scan et doublons. Le plugin ne modifie, ne déplace
et ne supprime aucun fichier : il lit vos dossiers et retient seulement vos choix.

## 1. Télécharger

Page des versions : https://github.com/Yann33320/Ableton-Drumkit-organizer/releases
Télécharger `DrumkitOrganizer-Windows.zip` ou `DrumkitOrganizer-Mac.zip` de la dernière version
(aucun compte GitHub nécessaire), puis le dézipper.

Versions de développement (compte GitHub nécessaire) : onglet **Actions** du dépôt,
dernière compilation réussie, section **Artifacts**. Ce zip contient un autre zip : dézipper les deux.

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

Depuis la 0.2.0, le plugin est un **instrument** (il était un effet en 0.1). Si un ancien
Drumkit Organizer est posé sur une piste d'un de vos projets, supprimez-le puis reposez le nouveau.

1. Dans le navigateur d'Ableton, catégorie **Plug-ins** (ou **Instruments**) : trouver **Yann Pigeonneau > Drumkit Organizer**.
2. Le glisser sur une **piste MIDI** (la préécoute sort par cette piste).
3. Page **Bibliothèque** : cliquer **Choisir un dossier** (ou glisser un dossier dans la fenêtre).
   Le premier scan démarre aussitôt ; la barre lime en haut montre l'avancement.
   Conseil : commencer par un petit dossier, puis le gros.
4. Page **Doublons** : cliquer un groupe à gauche. Dans le Comparateur à droite :
   - cliquer **A**, **B**… ou directement sur une onde pour écouter ;
   - touche **espace** pendant la lecture : passe au son suivant au même instant ;
   - flèches **haut / bas** : groupe précédent / suivant ;
   - **Garder** sur une ligne pour choisir le son à garder, puis **Garder A** pour valider,
     **Garder tous** si ce sont en fait des sons différents, **Plus tard** pour passer.
5. Fermer puis rouvrir la fenêtre (ou Ableton) : les dossiers, le scan et vos choix sont toujours là,
   sans nouvelle analyse. Ajouter ou supprimer un fichier dans un dossier : une bannière ambre
   apparaît à la réouverture ; **Actualiser** ne relit que ce qui a changé.

Ce qu'il faut me signaler : un plantage, un scan qui n'avance plus, un doublon évident non détecté
ou deux sons différents signalés comme doublons (avec les noms des fichiers), une écoute muette,
un affichage mal placé. Une capture d'écran aide beaucoup.

Où sont gardées les données : `%APPDATA%\DrumkitOrganizer` (Windows) ou
`~/Library/Application Support/DrumkitOrganizer` (Mac), fichiers `settings.json` et `cache.json`.
Les supprimer remet le plugin à zéro sans toucher à vos samples.

## Version autonome (facultatif)

Le zip contient aussi une application (`Drumkit Organizer.exe` sur Windows,
`Drumkit Organizer.app` sur Mac) qui ouvre la même fenêtre sans Ableton.
Sur Mac, même commande `xattr -dr com.apple.quarantine` sur l'app si macOS la bloque.

## Mettre à jour

1. Dans la fenêtre du plugin, page **Réglages**, cliquer sur **Vérifier les mises à jour**.
2. Si une nouvelle version existe, le bouton devient **Télécharger vX.Y.Z** : cliquer dessus.
   Le zip arrive dans le dossier **Téléchargements**, qui s'ouvre automatiquement.
3. **Fermer Ableton**, dézipper, puis refaire l'installation (étape 2 ou 3 ci-dessus) en remplaçant
   les anciens fichiers. Sur Mac, refaire aussi les deux commandes `xattr`.
4. Rouvrir Ableton : le numéro de version en haut de la fenêtre doit avoir changé.
