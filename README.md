# Twinless (anciennement Ableton Drumkit Organizer)

Plugin (VST3 / AU) qui s'ouvre dans Ableton Live pour repérer les doublons d'une
bibliothèque de drumkits (sons identiques, quasi-identiques, noms identiques),
les faire écouter, les trier par catégorie, puis créer une bibliothèque propre où chaque son
existe une seule fois, sans jamais toucher aux dossiers d'origine.

État : **version 1.0.0**. Le plugin est un instrument : choix des dossiers, scan avec cache, détection des doublons exacts, quasi-doublons et noms identiques, comparateur avec écoute, tri par catégorie et genre (pads, correction en un clic), création de la bibliothèque propre (un dossier par catégorie), Journal avec annulation, et mise à jour depuis le plugin (avec confirmation).

- Télécharger : [Releases](https://github.com/Yann33320/Ableton-Drumkit-organizer/releases)
- Publier une version : mettre à jour `VERSION` dans `CMakeLists.txt`, puis sur GitHub **Releases > Draft a new release**, tag `vX.Y.Z` identique, **Publish**. Les zips Mac et Windows s'ajoutent seuls à la Release en une dizaine de minutes.
- Installer et tester : [docs/INSTALLATION.md](docs/INSTALLATION.md)
- Compiler soi-même : CMake 3.22+ et un compilateur C++17, puis
  `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`.
  JUCE 9.0.6 est téléchargé automatiquement.
- Tests du moteur : `ctest --test-dir build -C Release --output-on-failure`.

Logiciel libre sous licence [AGPLv3](LICENSE). Construit avec [JUCE](https://juce.com).
