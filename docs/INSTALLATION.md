# Installer et tester Drumkit Organizer

Version 1.0.0 : dossiers, scan, doublons, tri par catégorie et bibliothèque propre.
Le plugin ne modifie, ne déplace et ne supprime jamais vos fichiers d'origine : il les lit, et
n'écrit que dans le nouveau dossier « bibliothèque propre » que vous choisissez.

## 1. Télécharger

Page des versions : https://github.com/Yann33320/Ableton-Drumkit-organizer/releases
Télécharger `DrumkitOrganizer-vX.Y.Z-Windows.zip` ou `DrumkitOrganizer-vX.Y.Z-Mac.zip` de la dernière version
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
5. Page **Tri** : une grille de pads, un par catégorie (Kick, Snare, Hi-hat…), avec le nombre de sons.
   Seuls les sons qui iront dans la bibliothèque propre sont comptés (les doublons écartés non).
   - cliquer un pad : ses sons s'affichent à droite ; cliquer un nom pour l'écouter ;
   - LED ambre **À VÉRIFIER** : l'outil hésite (indice faible ou deux catégories possibles) ;
     **✓ Valider** accepte la suggestion, **Changer ▾** range le son ailleurs ;
   - **Valider les suggestions** fait de même pour tout le pad, **Tout déplacer…** déplace
     les sons sélectionnés (ou tout le pad) vers une autre catégorie ;
   - en haut : filtrer par genre ou par kit ; un kit choisi, **Genre du kit** le corrige en une fois.
   Les corrections sont enregistrées aussitôt ; rien n'est copié à ce stade.
6. **Créer la bibliothèque propre…** (bouton lime en bas du Tri) : choisir un dossier **en dehors**
   de vos dossiers de samples, relire le résumé (sons copiés, doublons laissés de côté, place),
   puis **Créer**. Un dossier par catégorie, noms d'origine (« _2 » si deux sons différents ont le
   même nom). « Interrompre » s'arrête proprement. Refaire la création dans le même dossier après
   un nouveau scan n'ajoute que les nouveaux sons.
7. Page **Journal** : chaque création y est inscrite. **Ouvrir** montre le dossier, **Annuler**
   supprime exactement les fichiers copiés par cette création (vos samples d'origine ne bougent pas).
8. Fermer puis rouvrir la fenêtre (ou Ableton) : les dossiers, le scan et vos choix sont toujours là,
   sans nouvelle analyse. Ajouter ou supprimer un fichier dans un dossier : une bannière ambre
   apparaît à la réouverture ; **Actualiser** ne relit que ce qui a changé.

Ce qu'il faut me signaler : un plantage, un scan qui n'avance plus, un doublon évident non détecté
ou deux sons différents signalés comme doublons (avec les noms des fichiers), une écoute muette,
un son rangé dans une mauvaise catégorie (avec son nom et son dossier), un fichier manquant ou en
trop dans la bibliothèque propre, un affichage mal placé. Une capture d'écran aide beaucoup.

Où sont gardées les données : `%APPDATA%\DrumkitOrganizer` (Windows) ou
`~/Library/Application Support/DrumkitOrganizer` (Mac) : `settings.json`, `cache.json`, `journal.json`,
et les mots-clés du tri `categories.txt` et `genres.txt` (modifiables : Réglages > Tri).
Les supprimer remet le plugin à zéro sans toucher à vos samples.

## Version autonome (facultatif)

Le zip contient aussi une application (`Drumkit Organizer.exe` sur Windows,
`Drumkit Organizer.app` sur Mac) qui ouvre la même fenêtre sans Ableton.
Sur Mac, même commande `xattr -dr com.apple.quarantine` sur l'app si macOS la bloque.

## Mettre à jour

Depuis la version 1.0, le plugin se met à jour lui-même, après votre accord :

1. Dans la fenêtre du plugin, page **Réglages**, cliquer sur **Vérifier les mises à jour**.
2. Si une nouvelle version existe, le bouton devient **Télécharger vX.Y.Z** : cliquer dessus.
   Le zip arrive dans le dossier **Téléchargements**.
3. Le bouton devient **Installer la vX.Y.Z** : cliquer dessus, puis **Installer** pour confirmer.
   - Windows : Windows demande une autorisation (le plugin est dans Program Files) : accepter.
   - Mac : une fenêtre Terminal s'ouvre. Si le plugin est dans un dossier protégé, elle demande le
     mot de passe de la session Mac.
4. **Enregistrer le projet et fermer Ableton.** La fenêtre d'installation attend la fermeture,
   remplace le plugin, puis affiche « Terminé ». Appuyer sur Entrée pour la fermer.
5. Rouvrir Ableton : le numéro de version en haut de la fenêtre doit avoir changé.

Vos sons, vos réglages, le cache et le Journal ne sont pas touchés. Si l'installation échoue,
l'ancienne version reste en place et la fenêtre le dit : on peut alors installer à la main avec le
zip (étape 2 ou 3 ci-dessus, en remplaçant les anciens fichiers ; sur Mac, refaire aussi les deux
commandes `xattr`).
