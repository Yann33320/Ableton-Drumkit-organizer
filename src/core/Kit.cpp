#include "Kit.h"

namespace dko
{
namespace
{
    std::vector<float> emptySteps()   { return std::vector<float> ((size_t) Kit::maxSteps, 0.0f); }

    juce::String floatsToString (const std::vector<float>& v)
    {
        // Cases vides → « 0 », sinon deux décimales : lisible et compact.
        juce::StringArray parts;
        for (auto x : v)
            parts.add (x <= 0.0f ? juce::String ("0") : juce::String (x, 2));
        return parts.joinIntoString (" ");
    }

    std::vector<float> stringToFloats (const juce::String& s, float fallback)
    {
        std::vector<float> v ((size_t) Kit::maxSteps, fallback);
        auto tokens = juce::StringArray::fromTokens (s, " ", "");
        for (int i = 0; i < juce::jmin (tokens.size(), Kit::maxSteps); ++i)
            v[(size_t) i] = juce::jlimit (0.0f, 1.0f, tokens[i].getFloatValue());
        return v;
    }

    // Écart (en doubles-croches) d'une case, d'après le swing et le décalage de la piste.
    double offsetInSteps (const Track& t, juce::int64 step, double bpm)
    {
        auto off = (step & 1) != 0 ? (double) t.swing * 0.5 : 0.0;
        off += (double) t.nudge * 0.025 * bpm / 15.0;     // 25 ms max ; une case = 15 / bpm secondes
        return off;
    }
}

float Track::stepAt (int pattern, int step) const
{
    if (! juce::isPositiveAndBelow (pattern, (int) steps.size()) || ! juce::isPositiveAndBelow (step, Kit::maxSteps))
        return 0.0f;
    return steps[(size_t) pattern][(size_t) step];
}

float Track::gainOf (float level)
{
    return level <= 0.001f ? 0.0f : juce::Decibels::decibelsToGain (-60.0f + 66.0f * juce::jlimit (0.0f, 1.0f, level));
}

juce::String Kit::patternName (int index)
{
    juce::String s;
    for (int n = index; ; n = n / 26 - 1)
    {
        s = juce::String::charToString ((juce::juce_wchar) ('A' + n % 26)) + s;
        if (n < 26)
            break;
    }
    return s;
}

juce::String Kit::initials (const juce::String& name)
{
    auto words = juce::StringArray::fromTokens (name.trim(), " _-", "");
    words.removeEmptyStrings();

    if (words.isEmpty())
        return "?";

    if (words.size() == 1)
    {
        const auto w = words[0];
        return (w.length() <= 3 ? w : w.substring (0, 2)).toUpperCase();
    }

    // « Kick 2 » → K2 ; « HH fermé » → HF ; « Open Hat 09 » → OH
    auto first = words[0].substring (0, 1).toUpperCase();
    const auto second = words[1];
    return first + (second.containsOnly ("0123456789") ? second.substring (0, 2) : second.substring (0, 1).toUpperCase());
}

Kit Kit::makeDefault()
{
    Kit k;
    k.patterns.push_back ({});
    k.accent.assign ((size_t) maxSteps, 1.0f);

    // Noms et catégories (couleurs) d'un kit classique ; aucun son chargé.
    const std::pair<const char*, int> names[] = {
        { "Kick 1", 0 }, { "Kick 2", 0 }, { "Snare", 1 }, { "Clap", 2 },
        { "HH fermé", 3 }, { "HH ouvert", 4 }, { "Perc", 7 }, { "808", 8 } };

    for (auto& [n, c] : names)
        k.addTrack (juce::String::fromUTF8 (n), c);

    // HH fermé et HH ouvert se coupent l'un l'autre, comme sur une vraie charleston.
    k.tracks[4].choke = k.tracks[5].choke = 1;
    return k;
}

Track& Kit::addTrack (const juce::String& n, int category)
{
    Track t;
    t.id = nextId++;
    t.name = n.isNotEmpty() ? n : "Piste " + juce::String ((int) tracks.size() + 1);
    t.category = category;
    t.note = juce::jlimit (0, 127, 36 + (int) tracks.size());
    t.steps.assign (juce::jmax ((size_t) 1, patterns.size()), emptySteps());
    tracks.push_back (std::move (t));
    return tracks.back();
}

void Kit::removeTrack (int index)
{
    if (juce::isPositiveAndBelow (index, (int) tracks.size()))
        tracks.erase (tracks.begin() + index);
}

void Kit::moveTrack (int from, int to)
{
    if (! juce::isPositiveAndBelow (from, (int) tracks.size()))
        return;

    to = juce::jlimit (0, (int) tracks.size() - 1, to);
    if (from == to)
        return;

    auto t = std::move (tracks[(size_t) from]);
    tracks.erase (tracks.begin() + from);
    tracks.insert (tracks.begin() + to, std::move (t));
}

int Kit::addPattern (int copyFrom)
{
    Pattern p;
    if (juce::isPositiveAndBelow (copyFrom, (int) patterns.size()))
        p = patterns[(size_t) copyFrom];
    patterns.push_back (p);

    for (auto& t : tracks)
    {
        t.steps.resize (patterns.size() - 1, emptySteps());
        t.steps.push_back (juce::isPositiveAndBelow (copyFrom, (int) t.steps.size()) ? t.steps[(size_t) copyFrom] : emptySteps());
    }

    return (int) patterns.size() - 1;
}

void Kit::removePattern (int index)
{
    if (patterns.size() <= 1 || ! juce::isPositiveAndBelow (index, (int) patterns.size()))
        return;

    patterns.erase (patterns.begin() + index);
    for (auto& t : tracks)
        if (juce::isPositiveAndBelow (index, (int) t.steps.size()))
            t.steps.erase (t.steps.begin() + index);

    // L'ordre de lecture perd ce pattern ; les suivants changent de lettre.
    std::vector<int> c;
    for (auto p : chain)
        if (p != index)
            c.push_back (p > index ? p - 1 : p);
    chain = std::move (c);
    editPattern = juce::jlimit (0, (int) patterns.size() - 1, editPattern > index ? editPattern - 1 : editPattern);
}

int Kit::indexOfTrack (int id) const
{
    for (int i = 0; i < (int) tracks.size(); ++i)
        if (tracks[(size_t) i].id == id)
            return i;
    return -1;
}

int Kit::totalSteps() const
{
    if (patterns.empty())
        return 16;

    if (chain.empty())
        return patterns[(size_t) juce::jlimit (0, (int) patterns.size() - 1, editPattern)].length;

    int total = 0;
    for (auto p : chain)
        total += patterns[(size_t) juce::jlimit (0, (int) patterns.size() - 1, p)].length;
    return juce::jmax (1, total);
}

Kit::Position Kit::locate (juce::int64 absoluteStep) const
{
    Position pos;
    if (patterns.empty())
        return pos;

    const auto total = (juce::int64) totalSteps();
    auto s = (int) (((absoluteStep % total) + total) % total);

    if (chain.empty())
    {
        pos.pattern = juce::jlimit (0, (int) patterns.size() - 1, editPattern);
        pos.step = s;
        return pos;
    }

    for (int i = 0; i < (int) chain.size(); ++i)
    {
        const auto p = juce::jlimit (0, (int) patterns.size() - 1, chain[(size_t) i]);
        const auto len = patterns[(size_t) p].length;
        if (s < len)
        {
            pos.chainIndex = i;
            pos.pattern = p;
            pos.step = s;
            return pos;
        }
        s -= len;
    }

    return pos;
}

float Kit::accentAt (int step) const
{
    if (accentAmount <= 0.0f || ! juce::isPositiveAndBelow (step, (int) accent.size()))
        return 1.0f;
    return 1.0f - accentAmount * (1.0f - accent[(size_t) step]);
}

void Kit::applyAccentShape (int shape, int period)
{
    accent.assign ((size_t) maxSteps, 1.0f);
    period = juce::jmax (2, period);

    for (int i = 0; i < maxSteps; ++i)
    {
        const auto phase = (float) (i % period) / (float) period;
        float v = 1.0f;
        switch (shape)
        {
            case 1: v = 0.5f + 0.5f * std::cos (phase * juce::MathConstants<float>::twoPi); break;   // fort sur le temps
            case 2: v = phase < 0.5f ? 1.0f - 2.0f * phase : 2.0f * phase - 1.0f; break;            // fort, creux, fort
            case 3: v = (float) (i % period) / (float) (period - 1); break;                          // monte
            case 4: v = 1.0f - (float) (i % period) / (float) (period - 1); break;                   // descend
            default: break;
        }
        accent[(size_t) i] = juce::jlimit (0.0f, 1.0f, v);
    }
}

//==============================================================================
juce::ValueTree Kit::toTree() const
{
    juce::ValueTree root ("TwinlessKit");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("name", name, nullptr);
    root.setProperty ("tempo", tempo, nullptr);
    root.setProperty ("sync", sync, nullptr);
    root.setProperty ("beatsPerBar", beatsPerBar, nullptr);
    root.setProperty ("beatUnit", beatUnit, nullptr);
    root.setProperty ("editPattern", editPattern, nullptr);
    root.setProperty ("nextId", nextId, nullptr);
    root.setProperty ("accent", floatsToString (accent), nullptr);
    root.setProperty ("accentAmount", accentAmount, nullptr);

    juce::StringArray c;
    for (auto p : chain)
        c.add (juce::String (p));
    root.setProperty ("chain", c.joinIntoString (" "), nullptr);

    juce::ValueTree pats ("Patterns");
    for (auto& p : patterns)
    {
        juce::ValueTree pt ("Pattern");
        pt.setProperty ("length", p.length, nullptr);
        pats.appendChild (pt, nullptr);
    }
    root.appendChild (pats, nullptr);

    juce::ValueTree trs ("Tracks");
    for (auto& t : tracks)
    {
        juce::ValueTree tr ("Track");
        tr.setProperty ("id", t.id, nullptr);
        tr.setProperty ("name", t.name, nullptr);
        tr.setProperty ("sample", t.sample, nullptr);
        tr.setProperty ("category", t.category, nullptr);
        tr.setProperty ("mute", t.mute, nullptr);
        tr.setProperty ("solo", t.solo, nullptr);
        tr.setProperty ("level", t.level, nullptr);
        tr.setProperty ("pan", t.pan, nullptr);
        tr.setProperty ("attack", t.attack, nullptr);
        tr.setProperty ("decay", t.decay, nullptr);
        tr.setProperty ("curve", t.curve, nullptr);
        tr.setProperty ("pitch", t.pitch, nullptr);
        tr.setProperty ("tone", t.tone, nullptr);
        tr.setProperty ("filter", t.filter, nullptr);
        tr.setProperty ("velSens", t.velSens, nullptr);
        tr.setProperty ("reverse", t.reverse, nullptr);
        tr.setProperty ("choke", t.choke, nullptr);
        tr.setProperty ("send1", t.send1, nullptr);
        tr.setProperty ("send2", t.send2, nullptr);
        tr.setProperty ("swing", t.swing, nullptr);
        tr.setProperty ("nudge", t.nudge, nullptr);
        tr.setProperty ("note", t.note, nullptr);
        tr.setProperty ("output", t.output, nullptr);

        for (auto& s : t.steps)
        {
            juce::ValueTree st ("Steps");
            st.setProperty ("v", floatsToString (s), nullptr);
            tr.appendChild (st, nullptr);
        }
        trs.appendChild (tr, nullptr);
    }
    root.appendChild (trs, nullptr);

    juce::ValueTree effects ("Effects");
    for (auto& f : fx)
    {
        juce::ValueTree e ("Fx");
        e.setProperty ("path", f.path, nullptr);
        e.setProperty ("name", f.name, nullptr);
        e.setProperty ("state", f.state, nullptr);
        e.setProperty ("return", f.ret, nullptr);
        e.setProperty ("separate", f.separate, nullptr);
        effects.appendChild (e, nullptr);
    }
    root.appendChild (effects, nullptr);
    return root;
}

Kit Kit::fromTree (const juce::ValueTree& root)
{
    Kit k;
    k.name = root.getProperty ("name", "Nouveau kit").toString();
    k.tempo = juce::jlimit (20.0, 400.0, (double) root.getProperty ("tempo", 120.0));
    k.sync = (bool) root.getProperty ("sync", true);
    k.beatsPerBar = juce::jlimit (1, 16, (int) root.getProperty ("beatsPerBar", 4));
    k.beatUnit = (int) root.getProperty ("beatUnit", 4) == 8 ? 8 : 4;
    k.nextId = juce::jmax (1, (int) root.getProperty ("nextId", 1));
    k.accent = stringToFloats (root.getProperty ("accent").toString(), 1.0f);
    k.accentAmount = juce::jlimit (0.0f, 1.0f, (float) root.getProperty ("accentAmount", 0.0f));

    for (auto p : root.getChildWithName ("Patterns"))
        k.patterns.push_back ({ juce::jlimit (1, maxSteps, (int) p.getProperty ("length", 16)) });
    if (k.patterns.empty())
        k.patterns.push_back ({});

    for (auto& c : juce::StringArray::fromTokens (root.getProperty ("chain").toString(), " ", ""))
        if (c.isNotEmpty() && juce::isPositiveAndBelow (c.getIntValue(), (int) k.patterns.size()))
            k.chain.push_back (c.getIntValue());

    k.editPattern = juce::jlimit (0, (int) k.patterns.size() - 1, (int) root.getProperty ("editPattern", 0));

    for (auto tr : root.getChildWithName ("Tracks"))
    {
        if ((int) k.tracks.size() >= maxTracks)
            break;

        Track t;
        t.id = (int) tr.getProperty ("id", k.nextId);
        k.nextId = juce::jmax (k.nextId, t.id + 1);
        t.name = tr.getProperty ("name").toString();
        t.sample = tr.getProperty ("sample").toString();
        t.category = juce::jlimit (0, 11, (int) tr.getProperty ("category", 11));
        t.mute = (bool) tr.getProperty ("mute", false);
        t.solo = (bool) tr.getProperty ("solo", false);
        t.level = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("level", t.level));
        t.pan = juce::jlimit (-1.0f, 1.0f, (float) tr.getProperty ("pan", 0.0f));
        t.attack = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("attack", 0.0f));
        t.decay = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("decay", 1.0f));
        t.curve = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("curve", 0.5f));
        t.pitch = juce::jlimit (-24.0f, 24.0f, (float) tr.getProperty ("pitch", 0.0f));
        t.tone = juce::jlimit (-1.0f, 1.0f, (float) tr.getProperty ("tone", 0.0f));
        t.filter = juce::jlimit (-1.0f, 1.0f, (float) tr.getProperty ("filter", 0.0f));
        t.velSens = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("velSens", 0.5f));
        t.reverse = (bool) tr.getProperty ("reverse", false);
        t.choke = juce::jlimit (0, 4, (int) tr.getProperty ("choke", 0));
        t.send1 = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("send1", 0.0f));
        t.send2 = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("send2", 0.0f));
        t.swing = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("swing", 0.0f));
        t.nudge = juce::jlimit (-1.0f, 1.0f, (float) tr.getProperty ("nudge", 0.0f));
        t.note = juce::jlimit (0, 127, (int) tr.getProperty ("note", 36));
        t.output = juce::jlimit (0, numOutputs, (int) tr.getProperty ("output", 0));

        for (auto st : tr)
            if (st.hasType ("Steps"))
                t.steps.push_back (stringToFloats (st.getProperty ("v").toString(), 0.0f));

        t.steps.resize (k.patterns.size(), emptySteps());
        k.tracks.push_back (std::move (t));
    }

    int i = 0;
    for (auto e : root.getChildWithName ("Effects"))
    {
        if (i >= 2)
            break;
        auto& f = k.fx[(size_t) i++];
        f.path = e.getProperty ("path").toString();
        f.name = e.getProperty ("name").toString();
        f.state = e.getProperty ("state").toString();
        f.ret = juce::jlimit (0.0f, 1.0f, (float) e.getProperty ("return", 1.0f));
        f.separate = (bool) e.getProperty ("separate", false);
    }

    return k;
}

juce::String Kit::toXml() const
{
    if (auto xml = toTree().createXml())
        return xml->toString();
    return {};
}

bool Kit::fromXml (const juce::String& text, Kit& out)
{
    const auto xml = juce::parseXML (text);
    if (xml == nullptr || ! xml->hasTagName ("TwinlessKit"))
        return false;

    out = fromTree (juce::ValueTree::fromXml (*xml));
    return true;
}

//==============================================================================
juce::MidiMessageSequence Kit::toMidi (int track) const
{
    // 960 tics par noire : une case = 240 tics.
    constexpr double ticksPerStep = 240.0;
    juce::MidiMessageSequence seq;

    const auto total = totalSteps();
    for (int s = 0; s < total; ++s)
    {
        const auto pos = locate (s);
        for (int i = 0; i < (int) tracks.size(); ++i)
        {
            if (track >= 0 && i != track)
                continue;

            const auto& t = tracks[(size_t) i];
            const auto v = t.stepAt (pos.pattern, pos.step);
            if (v <= 0.0f)
                continue;

            const auto vel = juce::jlimit (1, 127, juce::roundToInt (127.0f * v * accentAt (pos.step)));
            const auto start = juce::jmax (0.0, ((double) s + offsetInSteps (t, s, tempo)) * ticksPerStep);
            seq.addEvent (juce::MidiMessage::noteOn (1, t.note, (juce::uint8) vel), start);
            seq.addEvent (juce::MidiMessage::noteOff (1, t.note), start + ticksPerStep * 0.5);
        }
    }

    seq.updateMatchedPairs();
    seq.sort();
    return seq;
}

juce::MemoryBlock Kit::toMidiFile (int track) const
{
    juce::MidiFile file;
    file.setTicksPerQuarterNote (960);

    juce::MidiMessageSequence meta;
    meta.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / tempo)), 0.0);
    meta.addEvent (juce::MidiMessage::timeSignatureMetaEvent (beatsPerBar, beatUnit), 0.0);

    auto notes = toMidi (track);
    // Fin du clip calée sur la longueur exacte, pour qu'Ableton boucle juste.
    meta.addEvent (juce::MidiMessage::endOfTrack(), (double) totalSteps() * 240.0);

    if (juce::isPositiveAndBelow (track, (int) tracks.size()))
        meta.addEvent (juce::MidiMessage::textMetaEvent (3, tracks[(size_t) track].name), 0.0);

    notes.addSequence (meta, 0.0);
    notes.sort();
    file.addTrack (notes);

    juce::MemoryOutputStream out;
    file.writeTo (out);
    return out.getMemoryBlock();
}
} // namespace dko
