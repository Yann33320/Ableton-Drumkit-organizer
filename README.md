# Ableton Drumkit Organizer

Plugin (VST3 / AU) qui s'ouvre dans Ableton Live pour repérer les doublons d'une
bibliothèque de drumkits (sons identiques, quasi-identiques, noms identiques),
les faire écouter, puis aider à la ranger sans casser les projets Ableton.

État : **étape 1, fondation**. Le plugin s'installe et ouvre sa fenêtre ; les fonctionnalités arrivent aux étapes suivantes.

- Télécharger : [Releases](https://github.com/Yann33320/Ableton-Drumkit-organizer/releases)
- Publier une version : mettre à jour `VERSION` dans `CMakeLists.txt`, puis sur GitHub **Releases > Draft a new release**, tag `vX.Y.Z` identique, **Publish**. Les zips Mac et Windows s'ajoutent seuls à la Release en une dizaine de minutes.
- Installer et tester : [docs/INSTALLATION.md](docs/INSTALLATION.md)
- Compiler soi-même : CMake 3.22+ et un compilateur C++17, puis
  `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`.
  JUCE 9.0.6 est téléchargé automatiquement.

Logiciel libre sous licence [AGPLv3](LICENSE). Construit avec [JUCE](https://juce.com).
