#include "HomePage.h"

using namespace dko;

namespace
{
    constexpr int toDoWidth = 300;

    // Couleurs des pochettes : choisies d'après le nom du dossier, toujours la même pour un dossier.
    juce::Colour coverColour (const juce::String& name)
    {
        static const juce::uint32 colours[] = { 0xffa8304a, 0xff2456b8, 0xffb27a1c, 0xff1f8a68, 0xff6a3cc0, 0xffb2435f };
        return juce::Colour (colours[(juce::uint32) name.hashCode() % (juce::uint32) std::size (colours)]);
    }

    // Petite onde de batterie dessinée (décor de pochette), propre à chaque dossier.
    juce::Path coverWave (juce::Rectangle<float> r, int seed)
    {
        juce::Random rnd (seed);
        juce::Path top, bottom;
        const auto mid = r.getCentreY(), half = r.getHeight() * 0.5f;
        const auto decay = 4.5f + rnd.nextFloat() * 3.0f;
        const auto steps = 120;

        top.startNewSubPath (r.getX(), mid);
        for (int i = 0; i <= steps; ++i)
        {
            const auto t = (float) i / (float) steps;
            const auto env = std::exp (-t * decay) * (0.55f + 0.45f * std::abs (std::sin (t * 40.0f))) + 0.012f;
            const auto a = env * (0.85f + 0.15f * rnd.nextFloat()) * half;
            top.lineTo (r.getX() + t * r.getWidth(), mid - a);
        }
        for (int i = steps; i >= 0; --i)
        {
            const auto t = (float) i / (float) steps;
            const auto env = std::exp (-t * decay) * (0.55f + 0.45f * std::abs (std::sin (t * 40.0f))) + 0.012f;
            top.lineTo (r.getX() + t * r.getWidth(), mid + env * 0.9f * half);
        }
        top.closeSubPath();
        juce::ignoreUnused (bottom);
        return top;
    }
}

HomePage::HomePage (AppState& s) : state (s)
{
    theme::makePrimary (mainButton);
    mainButton.onClick = [this]
    {
        if (state.getSettings().folders.isEmpty()) chooseFolder();
        else                                       state.requestCreateLibrary();
    };

    secondButton.onClick = [this] { if (onNavigate) onNavigate (Target::duplicates); };
    theme::makeSolid (compareButton);
    compareButton.onClick = [this] { if (onNavigate) onNavigate (Target::duplicates); };

    for (auto* b : { &mainButton, &secondButton, &compareButton })
        addAndMakeVisible (b);

    state.addChangeListener (this);
    update();
}

HomePage::~HomePage()
{
    state.removeChangeListener (this);
}

void HomePage::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Choisir un dossier de samples"),
                                                   juce::File::getSpecialLocation (juce::File::userHomeDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.isDirectory())
                                  state.addFolder (f);
                          });
}

void HomePage::changeListenerCallback (juce::ChangeBroadcaster*)
{
    update();
}

void HomePage::update()
{
    stats = {};
    folders.clear();

    const auto results = state.getResults();
    const auto& changes = state.getChanges();

    for (auto& path : state.getSettings().folders)
    {
        Folder f;
        f.path = path;
        f.missing = ! juce::File (path).isDirectory();
        f.changed = changes.changedFolders.contains (path);
        folders.push_back (f);
    }

    if (results != nullptr)
    {
        stats.sounds = (int) results->sounds.size();
        stats.groups = (int) results->groups.size();

        for (auto& g : results->groups)
            if (state.statusOf (g) == AppState::Status::toCheck)
                ++stats.toCheck[juce::jlimit (0, 2, (int) g.type)];

        for (int i = 0; i < (int) results->sounds.size(); ++i)
        {
            const auto& sound = results->sounds[(size_t) i];
            const auto kept = state.isInLibrary (i);

            if (kept) ++stats.unique;
            else      stats.recoverable += sound.fileSize;

            for (auto& f : folders)
                if (sound.path.startsWith (f.path + juce::File::getSeparatorString()))
                {
                    ++f.sounds;
                    if (! kept) ++f.duplicates;
                    break;
                }
        }
    }

    const auto noFolder = folders.empty();
    mainButton.setButtonText (noFolder ? juce::String::fromUTF8 ("Ajouter un dossier") : juce::String::fromUTF8 ("Créer la bibliothèque"));
    mainButton.setEnabled (noFolder || (stats.sounds > 0 && ! state.isScanning() && ! state.isBuilding()));
    secondButton.setVisible (! noFolder);
    compareButton.setVisible (stats.toCheck[0] + stats.toCheck[1] + stats.toCheck[2] > 0);

    resized();
    repaint();
}

void HomePage::buildNebula()
{
    // Nuage de points façon « carte des sons », tiré au hasard mais toujours le même.
    const auto w = juce::jmax (1, hero.getWidth()), h = juce::jmax (1, hero.getHeight());
    nebula = juce::Image (juce::Image::ARGB, w, h, true);
    juce::Graphics g (nebula);

    struct Cluster { float x, y; int category; float weight; };
    const Cluster clusters[] = { { 0.52f, 0.62f, 7, 0.8f }, { 0.62f, 0.38f, 1, 0.9f }, { 0.78f, 0.28f, 2, 0.8f },
                                 { 0.86f, 0.52f, 3, 0.9f }, { 0.66f, 0.78f, 8, 0.7f }, { 0.74f, 0.62f, 9, 0.5f } };

    juce::Random rnd (7);
    const auto count = juce::jlimit (600, 2600, w * h / 120);

    for (int i = 0; i < count; ++i)
    {
        const auto px = 0.42f + rnd.nextFloat() * 0.58f, py = rnd.nextFloat();
        float weightSum = 0.0f, rr = 0.0f, gg = 0.0f, bb = 0.0f;

        for (auto& c : clusters)
        {
            const auto d = std::hypot (px - c.x, (py - c.y) * 0.6f);
            const auto wgt = c.weight * std::exp (-(d * d) / 0.012f);
            const auto col = theme::categoryColour (c.category);
            rr += wgt * col.getFloatRed(); gg += wgt * col.getFloatGreen(); bb += wgt * col.getFloatBlue();
            weightSum += wgt;
        }

        if (weightSum < 0.03f && rnd.nextFloat() > 0.25f)
            continue;

        const auto ws = juce::jmax (0.0001f, weightSum);
        const auto colour = juce::Colour::fromFloatRGBA (rr / ws, gg / ws, bb / ws, 1.0f);
        // Le nuage s'efface vers la gauche, sous le texte.
        const auto fade = juce::jlimit (0.0f, 1.0f, (px - 0.42f) / 0.25f);
        const auto alpha = juce::jlimit (0.05f, 0.85f, 0.15f + weightSum * 0.6f) * fade;
        const auto size = 1.0f + rnd.nextFloat() * 1.4f;
        g.setColour (colour.withAlpha (alpha));
        g.fillEllipse (px * (float) w, py * (float) h, size, size);
    }
}

void HomePage::resized()
{
    auto r = getLocalBounds().reduced (16, 0).withTrimmedBottom (18).withTrimmedTop (4);
    const auto heroHeight = juce::jlimit (220, 320, (int) (r.getHeight() * 0.42f));
    auto top = r.removeFromTop (heroHeight);

    const auto showToDo = ! folders.empty();
    toDo = showToDo ? top.removeFromRight (toDoWidth) : juce::Rectangle<int>();
    if (showToDo) top.removeFromRight (24);

    if (hero.getWidth() != top.getWidth() || hero.getHeight() != top.getHeight())
    {
        hero = top;
        buildNebula();
    }
    hero = top;

    // Boutons de la bannière.
    auto buttons = hero.reduced (40, 0).withTrimmedTop (hero.getHeight() - 92).removeFromTop (44);
    mainButton.setBounds (buttons.removeFromLeft (200));
    buttons.removeFromLeft (12);
    secondButton.setBounds (buttons.removeFromLeft (180));

    if (showToDo)
        compareButton.setBounds (toDo.reduced (28, 0).withTrimmedTop (toDo.getHeight() - 74).removeFromTop (46));

    r.removeFromTop (22);
    statsRow = r.removeFromTop (88);
    r.removeFromTop (18);
    foldersHeader = r.removeFromTop (34);
    seeAll = foldersHeader.withTrimmedLeft (foldersHeader.getWidth() - 90);
    r.removeFromTop (10);
    foldersArea = r;

    covers.clear();
    if (! folders.empty() && foldersArea.getHeight() > 60)
    {
        const auto columns = juce::jlimit (1, 4, juce::jmin ((int) folders.size(), foldersArea.getWidth() / 260));
        const auto gap = 22;
        const auto w = (foldersArea.getWidth() - gap * (columns - 1)) / columns;
        for (int i = 0; i < columns; ++i)
            covers.push_back ({ foldersArea.getX() + i * (w + gap), foldersArea.getY(), w, foldersArea.getHeight() });
    }
}

void HomePage::paint (juce::Graphics& g)
{
    paintHero (g);
    paintToDo (g);
    paintStats (g);
    paintFolders (g);
}

void HomePage::paintHero (juce::Graphics& g)
{
    const auto r = hero.toFloat();
    juce::Path clip;
    clip.addRoundedRectangle (r, theme::mediaRadius);

    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (clip);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff10121a), r.getX(), r.getY(),
                                                 theme::background, r.getRight(), r.getBottom(), false));
        g.fillRect (r);
        g.drawImageAt (nebula, hero.getX(), hero.getY());
    }

    const auto noFolder = folders.empty();
    auto text = r.reduced (40.0f, 0.0f).withTrimmedTop (38.0f);

    // Pastille de version.
    const auto pillText = juce::String::fromUTF8 ("✦ Version ") + JucePlugin_VersionString;
    const auto pillWidth = juce::GlyphArrangement::getStringWidth (theme::bold (12.5f), pillText) + 26.0f;
    const auto pill = text.removeFromTop (28.0f).withWidth (pillWidth);
    g.setColour (theme::raised);
    g.fillRoundedRectangle (pill, 9.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (pill.reduced (0.5f), 9.0f, 1.0f);
    g.setColour (theme::text);
    g.setFont (theme::bold (12.5f));
    g.drawText (pillText, pill, juce::Justification::centred);

    text.removeFromTop (18.0f);
    g.setFont (theme::title (juce::jmin (32.0f, r.getWidth() / 20.0f)));
    g.drawText (noFolder ? juce::String::fromUTF8 ("Commencez par vos dossiers") : juce::String::fromUTF8 ("Créez votre bibliothèque propre"),
                text.removeFromTop (42.0f), juce::Justification::centredLeft, true);

    text.removeFromTop (6.0f);
    g.setColour (theme::text.withAlpha (0.72f));
    g.setFont (theme::body (14.5f));
    const auto sub = noFolder ? juce::String::fromUTF8 ("Ajoutez un ou plusieurs dossiers de drumkits. Ils sont analysés sans jamais être modifiés.")
                              : juce::String::fromUTF8 ("Chaque son copié une seule fois dans un nouveau dossier. Vos dossiers d'origine restent intacts.");
    g.drawFittedText (sub, text.removeFromTop (44.0f).withWidth (juce::jmin (text.getWidth(), 560.0f)).toNearestInt(),
                      juce::Justification::topLeft, 2);
}

void HomePage::paintToDo (juce::Graphics& g)
{
    if (toDo.isEmpty())
        return;

    theme::drawLine (g, toDo.toFloat().withWidth (1.0f), true);
    auto r = toDo.toFloat().reduced (36.0f, 0.0f).withTrimmedRight (-8.0f).withTrimmedTop (30.0f);

    g.setFont (theme::label());
    g.setColour (theme::textDim);
    g.drawText (juce::String::fromUTF8 ("À TRAITER"), r.removeFromTop (16.0f), juce::Justification::centredLeft);

    const auto total = stats.toCheck[0] + stats.toCheck[1] + stats.toCheck[2];
    auto big = r.removeFromTop (62.0f);
    g.setColour (theme::text);
    g.setFont (theme::title (52.0f));
    const auto number = juce::String (total);
    g.drawText (number, big, juce::Justification::centredLeft);
    const auto numberWidth = juce::GlyphArrangement::getStringWidth (theme::title (52.0f), number);
    g.setFont (theme::body (16.0f));
    g.setColour (theme::textDim);
    g.drawText (total > 1 ? "groupes" : "groupe", big.withTrimmedLeft (numberWidth + 12.0f).withTrimmedTop (18.0f),
                juce::Justification::centredLeft);

    if (total == 0)
    {
        g.setFont (theme::body (13.5f));
        g.drawFittedText (stats.sounds > 0 ? juce::String::fromUTF8 ("Tous les doublons ont été vérifiés. Vous pouvez créer la bibliothèque propre.")
                                           : juce::String::fromUTF8 ("Actualisez pour analyser vos dossiers."),
                          r.removeFromTop (60.0f).toNearestInt(), juce::Justification::topLeft, 3);
        return;
    }

    r.removeFromTop (6.0f);
    const std::pair<juce::Colour, const char*> rows[] = { { theme::red, "Identiques" }, { theme::amber, "Quasi identiques" }, { theme::violet, "Même nom" } };
    for (int i = 0; i < 3; ++i)
    {
        auto line = r.removeFromTop (28.0f);
        theme::drawLed (g, { line.getX() + 4.0f, line.getCentreY() }, rows[i].first, true, 8.0f);
        g.setColour (theme::text);
        g.setFont (theme::body (14.0f));
        g.drawText (juce::String::fromUTF8 (rows[i].second), line.withTrimmedLeft (20.0f), juce::Justification::centredLeft);
        g.setFont (theme::bold (14.0f));
        g.drawText (juce::String (stats.toCheck[i]), line, juce::Justification::centredRight);
    }
}

void HomePage::paintStats (juce::Graphics& g)
{
    auto r = statsRow.toFloat();
    theme::drawLine (g, r.withHeight (1.0f));
    theme::drawLine (g, r.withY (r.getBottom() - 1.0f).withHeight (1.0f));

    const auto colW = r.getWidth() / 4.0f;
    const juce::String values[] = { juce::String (stats.sounds),
                                    juce::String (stats.groups) + (stats.groups > 1 ? " groupes" : " groupe"),
                                    juce::String (stats.unique),
                                    theme::formatBytes (stats.recoverable) };
    const char* labels[] = { "SONS ANALYSÉS", "DOUBLONS", "SONS UNIQUES", "ESPACE RÉCUPÉRABLE" };
    const juce::Colour colours[] = { theme::accent, theme::red, theme::green, theme::lime };
    const int icons[] = { 4, 2, 3, 0 };

    for (int i = 0; i < 4; ++i)
    {
        auto col = juce::Rectangle<float> (r.getX() + colW * (float) i, r.getY(), colW, r.getHeight());
        if (i > 0)
            theme::drawLine (g, col.reduced (0.0f, 14.0f).withWidth (1.0f), true);

        auto in = col.reduced (i == 0 ? 0.0f : 22.0f, 14.0f).withTrimmedLeft (i == 0 ? 0.0f : 0.0f).withTrimmedRight (22.0f);
        auto iconBox = in.removeFromRight (40.0f).withSizeKeepingCentre (40.0f, 40.0f);
        g.setColour (colours[i].withAlpha (0.13f));
        g.fillRoundedRectangle (iconBox, 11.0f);
        theme::drawIcon (g, icons[i], iconBox.withSizeKeepingCentre (20.0f, 20.0f), colours[i], 1.8f);

        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 (labels[i]), in.removeFromTop (22.0f), juce::Justification::centredLeft, true);
        g.setFont (theme::bold (24.0f));
        g.setColour (theme::text);
        g.drawFittedText (values[i], in.toNearestInt(), juce::Justification::centredLeft, 1);
    }
}

void HomePage::paintFolders (juce::Graphics& g)
{
    g.setColour (theme::text);
    g.setFont (theme::bold (17.0f));
    g.drawText ("Dossiers suivis", foldersHeader, juce::Justification::centredLeft);
    g.setFont (theme::body (13.0f));
    g.setColour (hoveredCover == -2 ? theme::text : theme::textDim);
    g.drawText (folders.empty() ? juce::String() : juce::String ("Tout voir"), seeAll, juce::Justification::centredRight);

    if (folders.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::body (13.5f));
        g.drawText (juce::String::fromUTF8 ("Aucun dossier pour l'instant. Ajoutez-en un, ou glissez-le dans la page Dossiers."),
                    foldersArea.withHeight (40), juce::Justification::centredLeft);
        return;
    }

    for (int i = 0; i < (int) covers.size(); ++i)
    {
        const auto& f = folders[(size_t) i];
        const auto name = juce::File (f.path).getFileName();
        auto card = covers[(size_t) i].toFloat();
        auto image = card.withTrimmedBottom (58.0f);
        const auto colour = coverColour (name);

        juce::ColourGradient grad (colour.brighter (0.25f), image.getX() + image.getWidth() * 0.25f, image.getY() + image.getHeight() * 0.3f,
                                   colour.darker (0.85f), image.getRight(), image.getBottom(), true);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (image, theme::mediaRadius);
        if (i == hoveredCover)
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle (image, theme::mediaRadius);
        }

        const auto waveArea = image.reduced (image.getWidth() * 0.08f, 0.0f).withSizeKeepingCentre (image.getWidth() * 0.84f,
                                                                                                     juce::jmin (90.0f, image.getHeight() * 0.36f));
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.fillPath (coverWave (waveArea, name.hashCode()));

        // Nombre de sons, en bas à droite de la pochette.
        const auto count = juce::String (f.sounds) + " sons";
        g.setFont (theme::mono (11.5f));
        const auto cw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), count) + 16.0f;
        const auto countBox = juce::Rectangle<float> (image.getRight() - cw - 10.0f, image.getBottom() - 32.0f, cw, 22.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (countBox, 6.0f);
        g.setColour (juce::Colours::white);
        g.drawText (count, countBox, juce::Justification::centred);

        auto info = card.withTop (image.getBottom() + 10.0f).reduced (8.0f, 0.0f);
        const auto status = f.missing ? juce::String ("Introuvable") : f.changed ? juce::String::fromUTF8 ("Changements") : juce::String::fromUTF8 ("À jour");
        const auto statusColour = f.missing ? theme::red : f.changed ? theme::amber : theme::green;
        const auto pillWidth = juce::GlyphArrangement::getStringWidth (theme::body (12.0f), status) + 32.0f;
        theme::drawPill (g, info.getRight() - pillWidth, info.getCentreY(), statusColour, status);

        auto texts = info.withTrimmedRight (pillWidth + 8.0f);
        g.setColour (theme::text);
        g.setFont (theme::bold (14.5f));
        g.drawText (name, texts.removeFromTop (22.0f), juce::Justification::centredLeft, true);
        g.setColour (theme::textDim);
        g.setFont (theme::body (13.0f));
        g.drawText (juce::String (f.sounds) + " sons  " + juce::String::fromUTF8 ("·") + "  " + juce::String (f.duplicates) + " doublons",
                    texts.removeFromTop (20.0f), juce::Justification::centredLeft, true);
    }
}

void HomePage::mouseMove (const juce::MouseEvent& e)
{
    auto hovered = seeAll.contains (e.getPosition()) && ! folders.empty() ? -2 : -1;
    for (int i = 0; i < (int) covers.size(); ++i)
        if (covers[(size_t) i].contains (e.getPosition()))
            hovered = i;

    if (hovered != hoveredCover)
    {
        hoveredCover = hovered;
        setMouseCursor (hovered != -1 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void HomePage::mouseUp (const juce::MouseEvent& e)
{
    if (hoveredCover != -1 && e.mouseWasClicked() && onNavigate)
        onNavigate (Target::folders);
}
