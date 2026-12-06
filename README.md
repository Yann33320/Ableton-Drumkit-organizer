# Ableton Drumkit Organizer

Plugin (VST3 / AU) qui s'ouvre dans Ableton Live pour repérer les doublons d'une
bibliothèque de drumkits (sons identiques, quasi-identiques, noms identiques),
les faire écouter, puis aider à la ranger sans casser les projets Ableton.

État : **version 0.2.0** (intermédiaire). Le plugin est un instrument : choix des dossiers, scan avec cache, détection des doublons exacts, quasi-doublons et noms identiques, comparateur avec écoute. Le tri arrive en 0.3.0, la bibliothèque propre en 0.4.0.

- Télécharger : [Releases](https://github.com/Yann33320/Ableton-Drumkit-organizer/releases)
- Publier une version : mettre à jour `VERSION` dans `CMakeLists.txt`, puis sur GitHub **Releases > Draft a new release**, tag `vX.Y.Z` identique, **Publish**. Les zips Mac et Windows s'ajoutent seuls à la Release en une dizaine de minutes.
- Installer et tester : [docs/INSTALLATION.md](docs/INSTALLATION.md)
- Compiler soi-même : CMake 3.22+ et un compilateur C++17, puis
  `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`.
  JUCE 9.0.6 est téléchargé automatiquement.
- Tests du moteur : `ctest --test-dir build -C Release --output-on-failure`.

Logiciel libre sous licence [AGPLv3](LICENSE). Construit avec [JUCE](https://juce.com).
