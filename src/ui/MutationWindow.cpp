#include "MutationWindow.h"
#include "../core/Library.h"

namespace
{
    namespace syn = dko::synth;
    constexpr int cardWidth = 1120, cardHeight = 740;
    constexpr int numVariants = 6, numKitVariants = 4;

    juce::String fromUtf8 (const char* s)    { return juce::String::fromUTF8 (s); }

    juce::String seconds (float s)
    {
        return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s";
    }

    juce::String valueText (int p, float v)
    {
        switch (p)
        {
            case syn::note:
            {
                const auto midi = 69.0 + 12.0 * std::log2 ((double) v / 440.0);
                return juce::String (v, v < 100.0f ? 1 : 0) + " Hz  " + juce::MidiMessage::getMidiNoteName (juce::roundToInt (midi), true, true, 3);
            }
            case syn::glide:      return "x" + juce::String (1.0f + v / 1.6f, 2);
            case syn::bodyDecay: case syn::length: case syn::knockDecay: case syn::noiseDecay: case syn::glideTime:
                return seconds (v);
            case syn::noiseFreq:  return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
            case syn::clipType:   return v < 0.5f ? "Douce" : (v < 1.5f ? "Dure" : "Repli");
            case syn::drive:      return juce::String (juce::roundToInt (v / 1.5f * 100.0f)) + " %";
            case syn::knock:      return juce::String (juce::roundToInt (v / 3.0f * 100.0f)) + " %";
            case syn::asym:       return juce::String (juce::roundToInt (v / 0.6f * 100.0f)) + " %";
            default:              return juce::String (juce::roundToInt (v * 100.0f)) + " %";
        }
    }

    const char* const groupNames[] = { "Hauteur", "Enveloppe", "Couleur", "Niveaux" };
}

//==============================================================================
MutationWindow::MutationWindow (KitModel& k, SequencerEngine& e, int track)
    : kit (k), engine (e), index (track), original (k.get())
{
    setWantsKeyboardFocus (true);

    const auto* t = juce::isPositiveAndBelow (index, (int) original.tracks.size()) ? &original.tracks[(size_t) index] : nullptr;
    if (t != nullptr)
        family = syn::familyOf (t->category);

    // Ce qui ne doit pas bouger d'une famille à l'autre : la note d'une 808 est verrouillée.
    if (family == syn::Family::bass808)
        locked[(size_t) syn::note] = true;

    // Sons d'écoute précédents : effacés.
    juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Twinless Mutation").deleteRecursively();

    for (auto* b : { &trackMode, &wholeKit })
    {
        theme::makeChip (*b);
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }
    trackMode.setToggleState (true, juce::dontSendNotification);
    trackMode.onClick = [this] { setKitMode (false); };
    wholeKit.onClick  = [this] { setKitMode (true); };
    wholeKit.setTooltip (fromUtf8 ("4 variantes du kit complet : chaque piste mute dans sa famille, cadenas respectés"));

    theme::makeChip (again);
    theme::makeChip (cancel);
    theme::makePrimary (keep);
    again.setTooltip (fromUtf8 ("La variante choisie devient la nouvelle graine, et donne 6 nouvelles variantes"));
    keep.setTooltip (fromUtf8 ("La variante choisie remplace le son (Ctrl/Cmd+Z pour revenir)"));
    again.onClick = [this]
    {
        if (busy) return;
        if (kitMode)
        {
            if (! juce::isPositiveAndBelow (selected, (int) kitVariants.size())) return;
            kitSeeds = kitVariants[(size_t) selected].dna;
            kitHistory.push_back (kitSeeds);
        }
        else
        {
            if (! juce::isPositiveAndBelow (selected, (int) variants.size())) return;
            history.resize ((size_t) historyPos + 1);
            history.push_back (variants[(size_t) selected].dna);
            historyPos = (int) history.size() - 1;
        }
        ++generation;
        selected = -1;
        startGeneration();
    };
    keep.onClick = [this] { close (true); };
    cancel.onClick = [this] { close (false); };
    for (auto* b : { &again, &keep, &cancel })
        addAndMakeVisible (*b);

    intensity.setSliderStyle (juce::Slider::LinearHorizontal);
    intensity.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    intensity.setRange (1.0, 10.0, 1.0);
    intensity.setValue (4.0, juce::dontSendNotification);
    intensity.onDragEnd = [this] { if (! busy && (! history.empty() || kitMode)) { ++generation; selected = -1; startGeneration(); } };
    intensity.onValueChange = [this] { repaint(); };
    addAndMakeVisible (intensity);

    closeButton.setTooltip (fromUtf8 ("Fermer sans garder (Échap)"));
    closeButton.onClick = [this] { close (false); };
    addAndMakeVisible (closeButton);

    // Cadenas par groupe.
    for (int gr = 0; gr < 4; ++gr)
    {
        auto& b = groupLocks[(size_t) gr];
        b.setButtonText (groupNames[gr]);
        theme::makeChip (b);
        b.setClickingTogglesState (false);
        b.setTooltip (fromUtf8 ("Verrouiller tout le groupe : ces réglages ne bougent pas pendant la mutation"));
        b.onClick = [this, gr]
        {
            bool all = true;
            for (int p = 0; p < syn::numParams; ++p)
                if (syn::info (p).group == gr)
                    all = all && locked[(size_t) p];
            for (int p = 0; p < syn::numParams; ++p)
                if (syn::info (p).group == gr)
                    locked[(size_t) p] = ! all;
            syncSliders();
        };
        addAndMakeVisible (b);
    }

    // Réglages de l'ADN (le glissement, mesuré et fixe, est seulement affiché).
    for (int p = 0; p < syn::numParams; ++p)
    {
        if (syn::info (p).group == syn::groupFixed)
            continue;
        auto* row = rows.add (new ParamRow { p, {}, {} });
        auto& s = row->slider;
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setRange (0.0, 1.0, 0.0);
        s.onValueChange = [this, row] { if (! syncing) editParam (row->param, (float) row->slider.getValue()); };
        addAndMakeVisible (s);
    }

    startGeneration();
    syncSliders();
    startTimerHz (30);
}

MutationWindow::~MutationWindow()
{
    *alive = false;
    worker.removeAllJobs (true, 5000);
}

juce::File MutationWindow::createdFolder()
{
    return dko::Library::defaultDataFolder().getChildFile (fromUtf8 ("Sons créés"));
}

juce::File MutationWindow::tempFile()
{
    static int counter = 0;
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Twinless Mutation")
               .getChildFile ("Mutation " + juce::String (++counter) + "-" + juce::String (juce::Random::getSystemRandom().nextInt (100000)) + ".wav");
}

//==============================================================================
void MutationWindow::startGeneration()
{
    const auto id = ++job;
    busy = true;
    const auto level = (int) intensity.getValue();
    const auto locks = locked;
    const auto gen = generation;
    auto safe = juce::Component::SafePointer<MutationWindow> (this);
    auto flag = alive;
    const std::function<bool()> stop = [flag] { return ! flag->load(); };

    if (! kitMode)
    {
        const auto& tracks = kit.get().tracks;
        if (! juce::isPositiveAndBelow (index, (int) tracks.size()))
            return;

        // Graine : l'ADN enregistré, sinon le son de la piste refait avec le synthé.
        std::optional<Dna> seed;
        std::shared_ptr<const SampleData> audio;
        if (historyPos >= 0)
            seed = history[(size_t) historyPos];
        else if (Dna d; Dna::fromString (original.tracks[(size_t) index].dna, d))
            seed = d;
        else
            audio = kit.sampleOf (original.tracks[(size_t) index].sample);

        if (! seed.has_value() && audio == nullptr)
        {
            status = original.tracks[(size_t) index].sample.isEmpty() ? fromUtf8 ("La piste n'a pas de son : choisissez-en un d'abord.")
                                                                       : fromUtf8 ("Chargement du son…");
            busy = original.tracks[(size_t) index].sample.isNotEmpty();
            repaint();
            return;
        }

        status = seed.has_value() ? fromUtf8 ("Création des variantes…") : fromUtf8 ("Mesure du son…");
        repaint();

        std::vector<juce::File> files;
        for (int v = 0; v < numVariants + 1; ++v)
            files.push_back (tempFile());

        const auto fam = family;
        worker.addJob ([safe, flag, id, seed, audio, fam, level, locks, gen, files, stop]
        {
            const auto d = seed.has_value() ? *seed : syn::measure (audio->forward, audio->rate, fam, stop);
            if (! flag->load()) return;
            auto vars = syn::mutate (d, level, numVariants, locks, gen, stop);
            if (! flag->load()) return;
            for (size_t v = 0; v < vars.size(); ++v)
                syn::writeWav (syn::render (vars[v]), syn::renderRate, files[v]);
            syn::writeWav (syn::render (d), syn::renderRate, files.back());

            juce::MessageManager::callAsync ([safe, id, d, vars, files]
            {
                if (safe == nullptr || safe->job.load() != id)
                    return;
                if (safe->history.empty())
                {
                    safe->history.push_back (d);
                    safe->historyPos = 0;
                }
                safe->variants.clear();
                for (size_t v = 0; v < vars.size(); ++v)
                    safe->variants.push_back ({ vars[v], files[v] });
                safe->busy = false;
                safe->status.clear();
                safe->syncSliders();
                safe->repaint();
            });
        });
        return;
    }

    // Kit entier : chaque piste avec un son mute dans sa famille.
    const auto& tracks = original.tracks;
    std::vector<std::optional<Dna>> seeds (tracks.size());
    std::vector<std::shared_ptr<const SampleData>> audios (tracks.size());
    std::vector<syn::Family> families (tracks.size());
    for (size_t i = 0; i < tracks.size(); ++i)
    {
        families[i] = syn::familyOf (tracks[i].category);
        if (i < kitSeeds.size() && kitSeeds[i].get (syn::note) > 0.0f && ! kitHistory.empty())
            seeds[i] = kitSeeds[i];
        else if (Dna d; Dna::fromString (tracks[i].dna, d))
            seeds[i] = d;
        else if (tracks[i].sample.isNotEmpty())
            audios[i] = kit.sampleOf (tracks[i].sample);
    }

    std::vector<std::vector<juce::File>> files (numKitVariants);
    for (auto& f : files)
        for (size_t i = 0; i < tracks.size(); ++i)
            f.push_back (tempFile());

    status = fromUtf8 ("Création des variantes du kit…");
    repaint();

    worker.addJob ([safe, flag, id, seeds, audios, families, level, locks, gen, files, stop]
    {
        const auto n = seeds.size();
        std::vector<Dna> base (n);
        std::vector<bool> has (n, false);
        std::vector<KitVariant> out ((size_t) numKitVariants);
        for (auto& kv : out) { kv.dna.resize (n); kv.files.resize (n); }

        for (size_t i = 0; i < n; ++i)
        {
            if (! flag->load()) return;
            if (seeds[i].has_value())                         { base[i] = *seeds[i]; has[i] = true; }
            else if (audios[i] != nullptr)                    { base[i] = syn::measure (audios[i]->forward, audios[i]->rate, families[i], stop); has[i] = true; }
            if (! has[i])
                continue;

            auto trackLocks = locks;
            if (families[i] == syn::Family::bass808)
                trackLocks[(size_t) syn::note] = true;
            const auto vars = syn::mutate (base[i], level, numKitVariants, trackLocks, gen * 131u + (juce::uint32) i, stop);
            for (int v = 0; v < numKitVariants; ++v)
            {
                out[(size_t) v].dna[i] = vars[(size_t) v];
                out[(size_t) v].files[i] = files[(size_t) v][i];
                syn::writeWav (syn::render (vars[(size_t) v]), syn::renderRate, files[(size_t) v][i]);
            }

            const auto progress = juce::String ((int) i + 1) + " / " + juce::String ((int) n);
            juce::MessageManager::callAsync ([safe, id, progress]
            {
                if (safe != nullptr && safe->job.load() == id)
                {
                    safe->status = juce::String::fromUTF8 ("Création des variantes du kit… piste ") + progress;
                    safe->repaint();
                }
            });
        }
        if (! flag->load()) return;

        juce::MessageManager::callAsync ([safe, id, base, has, out]
        {
            if (safe == nullptr || safe->job.load() != id)
                return;
            if (safe->kitHistory.empty())
            {
                safe->kitSeeds = base;
                safe->kitHistory.push_back (base);
            }
            safe->kitVariants = out;
            for (size_t i = 0; i < has.size(); ++i)
                if (! has[i])
                    for (auto& kv : safe->kitVariants)
                        kv.files[i] = juce::File();
            safe->busy = false;
            safe->status.clear();
            safe->repaint();
        });
    });
}

void MutationWindow::setKitMode (bool on)
{
    if (on == kitMode || busy)
        return;
    restoreOriginal();
    kitMode = on;
    selected = -1;
    trackMode.setToggleState (! on, juce::dontSendNotification);
    wholeKit.setToggleState (on, juce::dontSendNotification);
    if (on ? kitVariants.empty() : variants.empty())
        startGeneration();
    syncSliders();
    resized();
    repaint();
}

//==============================================================================
void MutationWindow::restoreOriginal()
{
    const auto orig = original;
    kit.editQuiet ([orig] (dko::Kit& k)
    {
        for (auto& t : k.tracks)
        {
            const auto i = orig.indexOfTrack (t.id);
            if (i < 0) continue;
            const auto& o = orig.tracks[(size_t) i];
            t.sample = o.sample;
            t.dna = o.dna;
            t.edit = o.edit;
            t.reverse = o.reverse;
        }
    });
}

void MutationWindow::audition (const juce::File& file, const Dna* dna)
{
    const auto i = index;
    const auto path = file.getFullPathName();
    const auto dnaText = dna != nullptr ? dna->toString() : juce::String();
    kit.editQuiet ([i, path, dnaText] (dko::Kit& k)
    {
        if (! juce::isPositiveAndBelow (i, (int) k.tracks.size())) return;
        auto& t = k.tracks[(size_t) i];
        t.sample = path;
        t.dna = dnaText;
        t.edit = {};
        t.reverse = false;
    });
    pendingPath = path;
    pendingTicks = 0;
}

void MutationWindow::auditionKit (int v)
{
    if (! juce::isPositiveAndBelow (v, (int) kitVariants.size()))
        return;
    const auto kv = kitVariants[(size_t) v];
    const auto ids = [this]
    {
        std::vector<int> r;
        for (auto& t : original.tracks) r.push_back (t.id);
        return r;
    }();
    kit.editQuiet ([kv, ids] (dko::Kit& k)
    {
        for (size_t i = 0; i < ids.size() && i < kv.files.size(); ++i)
        {
            if (kv.files[i] == juce::File()) continue;
            const auto at = k.indexOfTrack (ids[i]);
            if (at < 0) continue;
            auto& t = k.tracks[(size_t) at];
            t.sample = kv.files[i].getFullPathName();
            t.dna = kv.dna[i].toString();
            t.edit = {};
            t.reverse = false;
        }
    });

    // Pour écouter un kit, il faut le pattern : on lance la lecture si elle ne tourne pas.
    if (! engine.isRunning())
    {
        engine.setInternalPlaying (true);
        startedPlayback = true;
    }
}

void MutationWindow::select (int v)
{
    selected = v;
    if (kitMode)
    {
        if (v < 0) restoreOriginal();
        else       auditionKit (v);
        repaint();
        return;
    }

    if (v < 0)
    {
        if (historyPos <= 0)
        {
            // La graine de départ, c'est le son d'origine de la piste.
            restoreOriginal();
            pendingPath = original.tracks[(size_t) index].sample;
            pendingTicks = 0;
        }
        else
        {
            const auto file = tempFile();
            syn::writeWav (syn::render (history[(size_t) historyPos]), syn::renderRate, file);
            audition (file, &history[(size_t) historyPos]);
        }
    }
    else if (juce::isPositiveAndBelow (v, (int) variants.size()))
    {
        audition (variants[(size_t) v].file, &variants[(size_t) v].dna);
    }
    syncSliders();
    repaint();
}

void MutationWindow::editParam (int param, float norm)
{
    if (! juce::isPositiveAndBelow (selected, (int) variants.size()))
        return;
    variants[(size_t) selected].dna.setNorm (param, norm);
    renderDue = juce::Time::getMillisecondCounterHiRes() + 120.0;
    repaint();
}

void MutationWindow::goToGeneration (int i)
{
    if (busy || ! juce::isPositiveAndBelow (i, kitMode ? (int) kitHistory.size() : (int) history.size()))
        return;
    if (kitMode)
        kitSeeds = kitHistory[(size_t) i];
    else
        historyPos = i;
    selected = -1;
    ++generation;
    startGeneration();
    repaint();
}

void MutationWindow::timerCallback()
{
    // Réglage de l'ADN modifié : nouveau rendu (rapide), puis écoute.
    if (renderDue > 0.0 && juce::Time::getMillisecondCounterHiRes() >= renderDue && juce::isPositiveAndBelow (selected, (int) variants.size()))
    {
        renderDue = 0.0;
        auto& v = variants[(size_t) selected];
        v.file = tempFile();
        syn::writeWav (syn::render (v.dna), syn::renderRate, v.file);
        audition (v.file, &v.dna);
    }

    // Le son choisi est chargé : on le joue (si la lecture tourne, le pattern le joue déjà).
    if (pendingPath.isNotEmpty())
    {
        if (kit.sampleOf (pendingPath) != nullptr)
        {
            pendingPath.clear();
            if (! engine.isRunning())
                engine.trigger (index, 1.0f);
        }
        else if (++pendingTicks > 90)
        {
            pendingPath.clear();
        }
    }

    // Son pas encore chargé à l'ouverture : on réessaie.
    if (busy && ! kitMode && history.empty() && status == fromUtf8 ("Chargement du son…")
        && kit.sampleOf (original.tracks[(size_t) index].sample) != nullptr)
        startGeneration();

    if (busy)
        repaint (diagramArea().toNearestInt());
}

void MutationWindow::close (bool keepIt)
{
    stopTimer();
    if (startedPlayback)
        engine.setInternalPlaying (false);

    struct Keep { int id; juce::File file; Dna dna; };
    std::vector<Keep> keeps;
    if (keepIt)
    {
        if (kitMode && juce::isPositiveAndBelow (selected, (int) kitVariants.size()))
        {
            const auto& kv = kitVariants[(size_t) selected];
            for (size_t i = 0; i < original.tracks.size() && i < kv.files.size(); ++i)
                if (kv.files[i] != juce::File())
                    keeps.push_back ({ original.tracks[i].id, kv.files[i], kv.dna[i] });
        }
        else if (! kitMode && juce::isPositiveAndBelow (selected, (int) variants.size()))
        {
            const auto& v = variants[(size_t) selected];
            if (renderDue > 0.0)
                syn::writeWav (syn::render (v.dna), syn::renderRate, v.file);
            keeps.push_back ({ original.tracks[(size_t) index].id, v.file, v.dna });
        }
        else if (! kitMode && historyPos > 0)
        {
            const auto file = tempFile();
            syn::writeWav (syn::render (history[(size_t) historyPos]), syn::renderRate, file);
            keeps.push_back ({ original.tracks[(size_t) index].id, file, history[(size_t) historyPos] });
        }
    }

    restoreOriginal();

    if (! keeps.empty())
    {
        // Les sons gardés vont dans « Sons créés » (dossier de Twinless), nommés d'après le kit et la piste.
        std::vector<std::pair<int, juce::String>> paths;
        for (auto& kp : keeps)
        {
            const auto i = original.indexOfTrack (kp.id);
            const auto name = juce::File::createLegalFileName (original.name + " - " + original.tracks[(size_t) i].name + " - mutation");
            const auto dest = createdFolder().getNonexistentChildFile (name, ".wav", false);
            createdFolder().createDirectory();
            if (kp.file.copyFileTo (dest))
                paths.push_back ({ kp.id, dest.getFullPathName() });
        }
        std::vector<std::pair<int, juce::String>> dnas;
        for (auto& kp : keeps)
            dnas.push_back ({ kp.id, kp.dna.toString() });
        kit.edit ([paths, dnas] (dko::Kit& k)
        {
            for (size_t j = 0; j < paths.size(); ++j)
            {
                const auto at = k.indexOfTrack (paths[j].first);
                if (at < 0) continue;
                auto& t = k.tracks[(size_t) at];
                t.sample = paths[j].second;
                t.dna = dnas[j].second;
                t.edit = {};
                t.reverse = false;
            }
        });
    }

    if (onClose)
        onClose();
}

//==============================================================================
void MutationWindow::syncSliders()
{
    const juce::ScopedValueSetter<bool> svs (syncing, true);
    const Dna* shown = nullptr;
    if (! kitMode)
    {
        if (juce::isPositiveAndBelow (selected, (int) variants.size()))  shown = &variants[(size_t) selected].dna;
        else if (historyPos >= 0)                                          shown = &history[(size_t) historyPos];
    }
    const auto seed = historyPos >= 0 && ! kitMode ? &history[(size_t) historyPos] : nullptr;

    for (auto* row : rows)
    {
        row->slider.setVisible (! kitMode);
        row->slider.setEnabled (shown != nullptr && selected >= 0 && ! busy);
        if (shown != nullptr)
            row->slider.setValue (shown->norm (row->param), juce::dontSendNotification);
        if (seed != nullptr)
            row->slider.setDoubleClickReturnValue (true, seed->norm (row->param));
    }
    for (int gr = 0; gr < 4; ++gr)
    {
        bool all = true;
        for (int p = 0; p < syn::numParams; ++p)
            if (syn::info (p).group == gr)
                all = all && locked[(size_t) p];
        groupLocks[(size_t) gr].setToggleState (all, juce::dontSendNotification);
    }
    again.setEnabled (selected >= 0);
    keep.setEnabled (selected >= 0 || (! kitMode && historyPos > 0));
    repaint();
}

//==============================================================================
juce::Rectangle<int> MutationWindow::card() const
{
    return getLocalBounds().withSizeKeepingCentre (juce::jmin (cardWidth, getWidth() - 40), juce::jmin (cardHeight, getHeight() - 40));
}

juce::Rectangle<float> MutationWindow::diagramArea() const
{
    const auto c = card();
    return juce::Rectangle<float> ((float) c.getX() + 32.0f, (float) c.getY() + 96.0f, 600.0f, 390.0f);
}

juce::Point<float> MutationWindow::variantCentre (int i) const
{
    const auto a = diagramArea();
    const auto centre = a.getCentre();
    if (i < 0)
        return centre;
    const auto count = kitMode ? numKitVariants : numVariants;
    const auto angle = juce::MathConstants<float>::twoPi * (float) i / (float) count - juce::MathConstants<float>::halfPi
                       + (kitMode ? juce::MathConstants<float>::pi / 4.0f : 0.0f);
    const auto radius = juce::jmin (a.getWidth(), a.getHeight()) * 0.38f;
    return { centre.x + std::cos (angle) * radius, centre.y + std::sin (angle) * radius };
}

int MutationWindow::variantAt (juce::Point<float> p) const
{
    if (p.getDistanceFrom (variantCentre (-1)) < 52.0f)
        return -1;
    const auto count = kitMode ? (int) kitVariants.size() : (int) variants.size();
    for (int i = 0; i < count; ++i)
        if (p.getDistanceFrom (variantCentre (i)) < 44.0f)
            return i;
    return -2;
}

juce::Rectangle<float> MutationWindow::historyDot (int i) const
{
    const auto c = card();
    return { (float) c.getX() + 32.0f + 130.0f + (float) i * 30.0f, (float) c.getBottom() - 54.0f, 22.0f, 22.0f };
}

void MutationWindow::resized()
{
    const auto c = card();
    closeButton.setBounds (c.getRight() - 32 - 40, c.getY() + 24, 40, 40);
    wholeKit.setBounds (closeButton.getX() - 16 - 110, c.getY() + 30, 110, 28);
    trackMode.setBounds (wholeKit.getX() - 6 - 110, c.getY() + 30, 110, 28);

    const auto d = diagramArea().toNearestInt();
    intensity.setBounds (d.getX() + 100, d.getBottom() + 34, 400, 24);
    auto buttons = juce::Rectangle<int> (d.getX() + 100, d.getBottom() + 78, 400, 40);
    again.setBounds (buttons.removeFromLeft (150));
    buttons.removeFromLeft (10);
    keep.setBounds (buttons.removeFromRight (130));
    buttons.removeFromRight (10);
    cancel.setBounds (buttons);

    // Colonne de droite : ADN du son.
    auto right = juce::Rectangle<int> (d.getRight() + 40, c.getY() + 96, c.getRight() - 32 - d.getRight() - 40, c.getHeight() - 96 - 24);
    right.removeFromTop (44);
    auto locksRow = right.removeFromTop (26);
    const auto gw = (locksRow.getWidth() - 3 * 6) / 4;
    for (auto& b : groupLocks)
    {
        b.setBounds (locksRow.removeFromLeft (gw));
        locksRow.removeFromLeft (6);
        b.setVisible (true);
    }
    right.removeFromTop (14);
    for (auto* row : rows)
    {
        auto r = right.removeFromTop (31);
        row->lockBox = r.removeFromLeft (20).withSizeKeepingCentre (18, 18);
        r.removeFromLeft (8);
        r.removeFromLeft (128);
        const auto sw = r.getWidth() - 96;
        row->slider.setBounds (r.removeFromLeft (sw).withSizeKeepingCentre (sw, 20));
    }
}

void MutationWindow::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f));
    const auto c = card().toFloat();
    g.setColour (theme::background);
    g.fillRoundedRectangle (c, theme::mediaRadius);
    g.setColour (theme::text.withAlpha (0.1f));
    g.drawRoundedRectangle (c.reduced (0.5f), theme::mediaRadius, 1.0f);

    if (! juce::isPositiveAndBelow (index, (int) original.tracks.size()))
        return;
    const auto& t = original.tracks[(size_t) index];
    const auto colour = theme::categoryColour (t.category);

    // En-tête.
    auto head = juce::Rectangle<float> (c.getX() + 32.0f, c.getY() + 22.0f, 560.0f, 46.0f);
    g.setFont (theme::label());
    g.setColour (theme::accent);
    g.drawText (fromUtf8 ("MUTATION  ·  ") + (kitMode ? juce::String ("KIT ENTIER") : t.name.toUpperCase()), head.removeFromTop (16.0f), juce::Justification::centredLeft);
    g.setFont (theme::title (22.0f));
    g.setColour (theme::text);
    g.drawFittedText (kitMode ? original.name : syn::familyName (family) + fromUtf8 ("  ·  ") + (t.sample.isEmpty() ? fromUtf8 ("Piste vide") : juce::File (t.sample).getFileNameWithoutExtension()),
                      head.toNearestInt(), juce::Justification::centredLeft, 1);

    // Schéma : graine au centre, variantes autour.
    const auto now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    const auto seedP = variantCentre (-1);
    const auto count = kitMode ? (int) kitVariants.size() : (int) variants.size();
    const auto slots = kitMode ? numKitVariants : numVariants;
    for (int i = 0; i < slots; ++i)
    {
        const auto p = variantCentre (i);
        const auto ready = i < count;
        g.setColour (theme::text.withAlpha (ready ? (i == selected ? 0.5f : 0.14f) : 0.05f));
        g.drawLine ({ seedP, p }, i == selected ? 1.6f : 1.0f);

        const auto r = 34.0f;
        const auto hot = i == hovered || i == selected;
        g.setColour ((ready ? colour : theme::textFaint).withAlpha (ready ? (hot ? 0.34f : 0.18f) : 0.06f));
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p));
        g.setColour ((ready ? colour : theme::textFaint).withAlpha (ready ? 1.0f : 0.3f));
        g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p), hot ? 2.4f : 1.4f);
        if (i == selected)
        {
            g.setColour (theme::text);
            g.drawEllipse (juce::Rectangle<float> (r * 2.0f + 12.0f, r * 2.0f + 12.0f).withCentre (p), 1.6f);
        }
        g.setFont (theme::bold (18.0f));
        g.setColour (ready ? theme::text : theme::textFaint);
        g.drawText (juce::String (i + 1), juce::Rectangle<float> (60.0f, 24.0f).withCentre (p), juce::Justification::centred);
    }
    {
        const auto r = 48.0f;
        const auto hot = hovered == -1 || selected == -1;
        if (busy)
        {
            const auto pulse = 0.5f + 0.5f * std::sin ((float) now * 5.0f);
            g.setColour (theme::accent.withAlpha (0.12f + 0.18f * pulse));
            g.fillEllipse (juce::Rectangle<float> (r * 2.0f + 30.0f * pulse, r * 2.0f + 30.0f * pulse).withCentre (seedP));
        }
        g.setColour (theme::accent.withAlpha (hot ? 0.3f : 0.18f));
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (seedP));
        g.setColour (theme::accent);
        g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (seedP), hot ? 2.6f : 1.8f);
        if (selected == -1)
        {
            g.setColour (theme::text);
            g.drawEllipse (juce::Rectangle<float> (r * 2.0f + 12.0f, r * 2.0f + 12.0f).withCentre (seedP), 1.6f);
        }
        g.setFont (theme::label());
        g.setColour (theme::text);
        g.drawText ("GRAINE", juce::Rectangle<float> (100.0f, 14.0f).withCentre (seedP.translated (0.0f, -7.0f)), juce::Justification::centred);
        g.setFont (theme::mono (11.0f));
        g.setColour (theme::textDim);
        const auto genIndex = kitMode ? (int) kitHistory.size() : historyPos + 1;
        g.drawText (fromUtf8 ("génération ") + juce::String (juce::jmax (1, genIndex)), juce::Rectangle<float> (120.0f, 14.0f).withCentre (seedP.translated (0.0f, 10.0f)), juce::Justification::centred);
    }

    if (status.isNotEmpty())
    {
        g.setFont (theme::body (13.0f));
        g.setColour (theme::textDim);
        g.drawText (status, diagramArea().removeFromBottom (20.0f), juce::Justification::centred);
    }
    else
    {
        g.setFont (theme::body (12.0f));
        g.setColour (theme::textFaint);
        g.drawText (kitMode ? fromUtf8 ("Cliquez une variante : le kit entier change (la lecture démarre)")
                            : fromUtf8 ("Cliquez une variante pour l'écouter ; la graine = le son de départ"),
                    diagramArea().removeFromBottom (20.0f), juce::Justification::centred);
    }

    // Intensité.
    {
        const auto ib = intensity.getBounds().toFloat();
        const auto level = (int) intensity.getValue();
        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (fromUtf8 ("INTENSITÉ"), ib.translated (0.0f, -22.0f).withHeight (16.0f), juce::Justification::centredLeft);
        g.setFont (theme::mono (11.5f));
        g.setColour (theme::text);
        g.drawText (juce::String (level) + fromUtf8 ("  ·  ") + (level <= 3 ? fromUtf8 ("retouches fines") : level <= 6 ? fromUtf8 ("variantes nettes") : fromUtf8 ("sons très différents")),
                    ib.translated (0.0f, -22.0f).withHeight (16.0f), juce::Justification::centredRight);
    }

    // Historique des générations.
    {
        const auto n = kitMode ? (int) kitHistory.size() : (int) history.size();
        const auto pos = kitMode ? n - 1 : historyPos;
        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (fromUtf8 ("GÉNÉRATIONS"), juce::Rectangle<float> (c.getX() + 32.0f, historyDot (0).getY(), 120.0f, 22.0f), juce::Justification::centredLeft);
        for (int i = 0; i < n; ++i)
        {
            const auto d = historyDot (i);
            if (i > 0)
            {
                g.setColour (theme::text.withAlpha (0.2f));
                g.fillRect (d.getX() - 8.0f, d.getCentreY() - 0.5f, 8.0f, 1.0f);
            }
            g.setColour (i == pos ? theme::accent : theme::raised);
            g.fillEllipse (d);
            g.setFont (theme::bold (10.5f));
            g.setColour (i == pos ? theme::onAccent : theme::textDim);
            g.drawText (juce::String (i + 1), d, juce::Justification::centred);
        }
    }

    // Colonne de droite.
    const auto right = juce::Rectangle<float> (diagramArea().getRight() + 40.0f, c.getY() + 96.0f, c.getRight() - 32.0f - diagramArea().getRight() - 40.0f, c.getHeight() - 120.0f);
    g.setColour (theme::text.withAlpha (0.08f));
    g.fillRect (right.getX() - 20.0f, right.getY(), 1.0f, right.getHeight() - 20.0f);
    g.setFont (theme::label());
    g.setColour (theme::accent);
    g.drawText (fromUtf8 ("ADN DU SON  ·  CADENAS"), right.withHeight (16.0f), juce::Justification::centredLeft);
    g.setFont (theme::body (11.5f));
    g.setColour (theme::textFaint);
    g.drawText (kitMode ? fromUtf8 ("Les cadenas s'appliquent à toutes les pistes")
                        : (selected >= 0 ? fromUtf8 ("Réglez la variante choisie ; double-clic = valeur de la graine")
                                         : fromUtf8 ("Choisissez une variante pour régler son ADN")),
                right.withY (right.getY() + 18.0f).withHeight (16.0f), juce::Justification::centredLeft);

    const Dna* shown = nullptr;
    if (! kitMode)
    {
        if (juce::isPositiveAndBelow (selected, (int) variants.size()))  shown = &variants[(size_t) selected].dna;
        else if (historyPos >= 0)                                          shown = &history[(size_t) historyPos];
    }
    const auto seed = ! kitMode && historyPos >= 0 ? &history[(size_t) historyPos] : nullptr;

    for (auto* row : rows)
    {
        const auto p = row->param;
        const auto lb = row->lockBox.toFloat();
        const auto isLocked = locked[(size_t) p];
        g.setColour (isLocked ? theme::accent : theme::raised);
        g.fillRoundedRectangle (lb.expanded (2.0f), 4.0f);
        theme::drawIcon (g, isLocked ? 26 : 27, lb.reduced (2.0f), isLocked ? theme::onAccent : theme::textDim, 1.4f);

        const auto labelArea = juce::Rectangle<float> (lb.getRight() + 8.0f, lb.getY() - 4.0f, 128.0f, 26.0f);
        g.setFont (theme::body (12.0f));
        g.setColour (isLocked ? theme::textDim : theme::text);
        g.drawFittedText (fromUtf8 (syn::info (p).label), labelArea.toNearestInt(), juce::Justification::centredLeft, 1);

        if (kitMode)
            continue;

        const auto sb = row->slider.getBounds().toFloat();
        if (shown != nullptr)
        {
            g.setFont (theme::mono (11.0f));
            const auto changed = seed != nullptr && shown != seed && std::abs (shown->norm (p) - seed->norm (p)) > 0.004f;
            g.setColour (changed ? theme::accent : theme::textDim);
            g.drawText (valueText (p, shown->get (p)), juce::Rectangle<float> (sb.getRight() + 6.0f, sb.getY(), 90.0f, sb.getHeight()), juce::Justification::centredRight);
        }
        if (seed != nullptr)
        {
            // Repère : valeur de la graine.
            const auto x = sb.getX() + 10.0f + (sb.getWidth() - 20.0f) * seed->norm (p);
            g.setColour (theme::text.withAlpha (0.55f));
            g.fillRect (x - 0.75f, sb.getY() - 1.0f, 1.5f, 5.0f);
        }
    }

    if (! kitMode && seed != nullptr)
    {
        auto fixed = juce::Rectangle<float> (right.getX(), (float) rows.getLast()->slider.getBottom() + 14.0f, right.getWidth(), 34.0f);
        g.setFont (theme::body (11.5f));
        g.setColour (theme::textFaint);
        g.drawFittedText (fromUtf8 ("Glissement de hauteur : départ ") + valueText (syn::glide, seed->get (syn::glide)) + fromUtf8 (", durée ")
                              + valueText (syn::glideTime, seed->get (syn::glideTime)) + fromUtf8 (" (mesuré sur le son d'origine, fixe)"),
                          fixed.toNearestInt(), juce::Justification::topLeft, 2);
    }
}

//==============================================================================
void MutationWindow::mouseMove (const juce::MouseEvent& e)
{
    const auto v = variantAt (e.position);
    if (v != hovered)
    {
        hovered = v;
        repaint (diagramArea().toNearestInt());
    }
    auto overDot = false;
    for (int i = 0; i < (int) (kitMode ? kitHistory.size() : history.size()); ++i)
        overDot = overDot || historyDot (i).contains (e.position);
    setMouseCursor (v != -2 || overDot ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void MutationWindow::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (! card().contains (e.getPosition()))
    {
        close (false);
        return;
    }

    if (busy)
        return;

    const auto v = variantAt (e.position);
    if (v != -2)
    {
        select (v);
        return;
    }

    for (int i = 0; i < (int) (kitMode ? kitHistory.size() : history.size()); ++i)
        if (historyDot (i).contains (e.position))
        {
            goToGeneration (i);
            return;
        }

    for (auto* row : rows)
        if (row->lockBox.expanded (3).contains (e.getPosition()))
        {
            locked[(size_t) row->param] = ! locked[(size_t) row->param];
            syncSliders();
            return;
        }
}

bool MutationWindow::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)          { close (false); return true; }
    if (key == juce::KeyPress::returnKey)          { if (keep.isEnabled()) close (true); return true; }
    if (key == juce::KeyPress::spaceKey)           { engine.trigger (index, 1.0f); return true; }
    const auto c = key.getTextCharacter();
    if (c >= '1' && c <= '6' && ! busy)
    {
        const auto v = (int) (c - '1');
        if (v < (kitMode ? (int) kitVariants.size() : (int) variants.size()))
            select (v);
        return true;
    }
    if ((c == 'g' || c == 'G') && ! busy && ! kitMode && selected < 0)
    {
        select (-1);
        return true;
    }
    return false;
}
