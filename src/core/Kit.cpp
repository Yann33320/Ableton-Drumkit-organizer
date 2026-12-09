#include "Kit.h"
#include <functional>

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

    std::vector<juce::int8> emptyBytes (juce::int8 v)   { return std::vector<juce::int8> ((size_t) Kit::maxSteps, v); }

    juce::String bytesToString (const std::vector<juce::int8>& v, juce::int8 neutral)
    {
        // Rien à garder si tout est neutre : la sauvegarde reste compacte.
        if (std::all_of (v.begin(), v.end(), [neutral] (juce::int8 x) { return x == neutral; }))
            return {};
        juce::StringArray parts;
        for (auto x : v)
            parts.add (juce::String ((int) x));
        return parts.joinIntoString (" ");
    }

    std::vector<juce::int8> stringToBytes (const juce::String& s, juce::int8 neutral, int lo, int hi)
    {
        auto v = emptyBytes (neutral);
        auto tokens = juce::StringArray::fromTokens (s, " ", "");
        for (int i = 0; i < juce::jmin (tokens.size(), Kit::maxSteps); ++i)
            v[(size_t) i] = (juce::int8) juce::jlimit (lo, hi, tokens[i].getIntValue());
        return v;
    }

    // Petit hasard reproductible (même résultat à chaque tour) pour le groove « Ivre ».
    float hash01 (juce::int64 n)
    {
        auto x = (juce::uint64) (n * 2654435761LL + 1013904223LL);
        x ^= x >> 13; x *= 0x5bd1e995; x ^= x >> 15;
        return (float) (x % 10000) / 10000.0f;
    }
}

juce::String filterTypeName (int type)
{
    static const char* names[] = { "SVF", "MS2", "DFM", "PRD", "Diode", "OTA", "Comb" };
    return names[juce::jlimit (0, numFilterTypes - 1, type)];
}

juce::String filterTypeDescription (int type)
{
    static const char* texts[] = {
        u8"Propre et transparent : sculpte le son sans le colorer (couper le bas d'un hat, le haut d'un kick).",
        u8"Sallen-Key façon MS-20 : la résonance est écrêtée en douceur, grain et mordant. Idéal snares, hats, breaks.",
        u8"Saturation réinjectée, progressive et chaude : épaissit kicks et toms en gardant la dynamique.",
        u8"Filtre en échelle (ladder) : résonance forte jusqu'à l'auto-oscillation. Balayages épais, effets « zap ».",
        u8"Échelle à diodes façon 303 : acide, agressif, plus sale. Hats et percussions métalliques.",
        u8"Cascade OTA façon Juno / Oberheim : doux et rond, saturation subtile. Toms et percussions chaudes.",
        u8"Filtre en peigne : résonances accordées sur la fréquence (snares « accordées », sons métalliques, flanger)." };
    return juce::String::fromUTF8 (texts[juce::jlimit (0, numFilterTypes - 1, type)]);
}

float Track::stepAt (int pattern, int step) const
{
    if (! juce::isPositiveAndBelow (pattern, (int) steps.size()) || ! juce::isPositiveAndBelow (step, Kit::maxSteps))
        return 0.0f;
    return steps[(size_t) pattern][(size_t) step];
}

int Track::rollAt (int pattern, int step) const
{
    if (! juce::isPositiveAndBelow (pattern, (int) rolls.size()) || ! juce::isPositiveAndBelow (step, Kit::maxSteps))
        return 1;
    return juce::jlimit (1, 4, (int) rolls[(size_t) pattern][(size_t) step]);
}

int Track::tuneAt (int pattern, int step) const
{
    if (! juce::isPositiveAndBelow (pattern, (int) tunes.size()) || ! juce::isPositiveAndBelow (step, Kit::maxSteps))
        return 0;
    return (int) tunes[(size_t) pattern][(size_t) step];
}

void Track::setRoll (int pattern, int step, int roll)
{
    if (juce::isPositiveAndBelow (pattern, (int) rolls.size()) && juce::isPositiveAndBelow (step, Kit::maxSteps))
        rolls[(size_t) pattern][(size_t) step] = (juce::int8) juce::jlimit (1, 4, roll);
}

void Track::setTune (int pattern, int step, int semitones)
{
    if (juce::isPositiveAndBelow (pattern, (int) tunes.size()) && juce::isPositiveAndBelow (step, Kit::maxSteps))
        tunes[(size_t) pattern][(size_t) step] = (juce::int8) juce::jlimit (-24, 24, semitones);
}

void Track::fitPatterns (size_t n)
{
    n = juce::jmax ((size_t) 1, n);
    steps.resize (n, emptySteps());
    rolls.resize (n, emptyBytes (1));
    tunes.resize (n, emptyBytes (0));
}

bool Track::Edit::isDefault() const
{
    return start <= 0.0f && end >= 1.0f && ! loop && fadeIn <= 0.0f && fadeOut <= 0.0f
        && stereo == 0 && ! invert && std::abs (gain) < 0.01f;
}

float Track::PitchEnv::valueAt (double t, double releasedAt) const
{
    const auto a = (double) attack * 0.001, d = juce::jmax (0.001, (double) decay * 0.001);
    const auto r = juce::jmax (0.001, (double) release * 0.001);
    const auto held = [&] (double x)
    {
        if (x < a)      return a > 0.0 ? x / a : 1.0;
        x -= a;
        if (x < d)      return 1.0 + ((double) sustain - 1.0) * (1.0 - std::pow (1.0 - x / d, 3.0));
        return (double) sustain;
    };
    if (releasedAt < 0.0 || t < releasedAt)
        return (float) held (t);
    const auto from = held (releasedAt);
    const auto x = (t - releasedAt) / r;
    return x >= 1.0 ? 0.0f : (float) (from * std::pow (1.0 - x, 3.0));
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

    // Noms et catégories (couleurs) d'un kit classique ; aucun son chargé.
    const std::pair<const char*, int> names[] = {
        { "Kick 1", 0 }, { "Kick 2", 0 }, { "Snare", 1 }, { "Clap", 2 },
        { "HH fermé", 3 }, { "HH ouvert", 4 }, { "Perc", 7 }, { "808", 8 } };

    for (auto& [n, c] : names)
        k.addTrack (juce::String::fromUTF8 (n), c);

    // HH fermé et HH ouvert se coupent l'un l'autre, comme sur une vraie charleston.
    k.tracks[4].choke = k.tracks[5].choke = 1;
    // 808 : une seule voix (les queues superposées baveraient et monteraient le volume).
    k.tracks[7].voices = 1;
    return k;
}

Track& Kit::addTrack (const juce::String& n, int category)
{
    Track t;
    t.id = nextId++;
    t.name = n.isNotEmpty() ? n : "Piste " + juce::String ((int) tracks.size() + 1);
    t.category = category;
    t.note = juce::jlimit (0, 127, 60 + (int) tracks.size());   // Do 3 (C3) dans Ableton, puis au-dessus
    t.fitPatterns (patterns.size());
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
        t.fitPatterns (patterns.size() - 1);
        const auto copy = juce::isPositiveAndBelow (copyFrom, (int) t.steps.size());
        t.steps.push_back (copy ? t.steps[(size_t) copyFrom] : emptySteps());
        t.rolls.push_back (copy ? t.rolls[(size_t) copyFrom] : emptyBytes (1));
        t.tunes.push_back (copy ? t.tunes[(size_t) copyFrom] : emptyBytes (0));
    }

    return (int) patterns.size() - 1;
}

void Kit::removePattern (int index)
{
    if (patterns.size() <= 1 || ! juce::isPositiveAndBelow (index, (int) patterns.size()))
        return;

    patterns.erase (patterns.begin() + index);
    for (auto& t : tracks)
    {
        t.fitPatterns (patterns.size() + 1);
        t.steps.erase (t.steps.begin() + index);
        t.rolls.erase (t.rolls.begin() + index);
        t.tunes.erase (t.tunes.begin() + index);
    }

    // L'ordre de lecture perd ce pattern ; les suivants changent de lettre.
    std::vector<int> c;
    for (auto p : chain)
        if (p != index)
            c.push_back (p > index ? p - 1 : p);
    chain = std::move (c);
    chainStart = juce::jlimit (0, juce::jmax (0, (int) chain.size() - 1), chainStart);
    editPattern = juce::jlimit (0, (int) patterns.size() - 1, editPattern > index ? editPattern - 1 : editPattern);
}

int Kit::indexOfTrack (int id) const
{
    for (int i = 0; i < (int) tracks.size(); ++i)
        if (tracks[(size_t) i].id == id)
            return i;
    return -1;
}

juce::int64 Kit::totalTicks() const
{
    if (patterns.empty())
        return 16 * 3;

    const auto ticksOf = [this] (int p)
    {
        const auto& pt = patterns[(size_t) juce::jlimit (0, (int) patterns.size() - 1, p)];
        return (juce::int64) pt.length * pt.stepTicks();
    };

    if (! playsChain())
        return ticksOf (editPattern);

    juce::int64 total = 0;
    for (auto p : chain)
        total += ticksOf (p);
    return juce::jmax ((juce::int64) 1, total);
}

int Kit::totalSteps() const
{
    return (int) ((totalTicks() + 2) / 3);
}

juce::int64 Kit::chainOffsetTicks() const
{
    if (! playsChain())
        return 0;
    juce::int64 offset = 0;
    for (int i = 0; i < juce::jmin (chainStart, (int) chain.size()); ++i)
    {
        const auto& pt = patterns[(size_t) juce::jlimit (0, (int) patterns.size() - 1, chain[(size_t) i])];
        offset += (juce::int64) pt.length * pt.stepTicks();
    }
    return offset;
}

Kit::Position Kit::locateTick (juce::int64 tick) const
{
    Position pos;
    if (patterns.empty())
        return pos;

    // Lecture depuis un pattern de l'ordre de lecture : le tour commence à chainStart.
    tick += chainOffsetTicks();
    const auto total = totalTicks();
    auto s = ((tick % total) + total) % total;

    const auto place = [&] (int chainIndex, int p, juce::int64 within)
    {
        const auto& pt = patterns[(size_t) p];
        pos.chainIndex = chainIndex;
        pos.pattern = p;
        pos.stepTicks = pt.stepTicks();
        pos.step = (int) (within / pos.stepTicks);
        pos.tickInStep = (int) (within % pos.stepTicks);
    };

    if (! playsChain())
    {
        place (0, juce::jlimit (0, (int) patterns.size() - 1, editPattern), s);
        return pos;
    }

    for (int i = 0; i < (int) chain.size(); ++i)
    {
        const auto p = juce::jlimit (0, (int) patterns.size() - 1, chain[(size_t) i]);
        const auto len = (juce::int64) patterns[(size_t) p].length * patterns[(size_t) p].stepTicks();
        if (s < len)
        {
            place (i, p, s);
            return pos;
        }
        s -= len;
    }

    return pos;
}

int Pattern::convertedLength (int length, bool toTriplet)
{
    return juce::jlimit (1, 64, toTriplet ? juce::roundToInt (length * 3.0 / 4.0) : juce::roundToInt (length * 4.0 / 3.0));
}

void Kit::setTriplet (int pattern, bool on)
{
    if (! juce::isPositiveAndBelow (pattern, (int) patterns.size()) || patterns[(size_t) pattern].triplet == on)
        return;

    auto& pt = patterns[(size_t) pattern];
    const auto oldTicks = pt.stepTicks();
    const auto oldLength = pt.length;
    pt.triplet = on;
    pt.length = Pattern::convertedLength (oldLength, on);
    const auto newTicks = pt.stepTicks();

    // Chaque coup va sur la case la plus proche du même instant (le plus fort gagne s'il y en a deux).
    for (auto& t : tracks)
    {
        t.fitPatterns (patterns.size());
        auto& v = t.steps[(size_t) pattern];
        auto& r = t.rolls[(size_t) pattern];
        auto& u = t.tunes[(size_t) pattern];
        const auto ov = v; const auto orr = r; const auto ou = u;
        std::fill (v.begin(), v.end(), 0.0f);
        std::fill (r.begin(), r.end(), (juce::int8) 1);
        std::fill (u.begin(), u.end(), (juce::int8) 0);
        for (int i = 0; i < oldLength && i < maxSteps; ++i)
        {
            if (ov[(size_t) i] <= 0.0f)
                continue;
            const auto j = juce::jlimit (0, pt.length - 1, juce::roundToInt ((double) (i * oldTicks) / (double) newTicks));
            if (ov[(size_t) i] > v[(size_t) j])
            {
                v[(size_t) j] = ov[(size_t) i];
                r[(size_t) j] = orr[(size_t) i];
                u[(size_t) j] = ou[(size_t) i];
            }
        }
    }
}

float Kit::accentAt (const Track& t, int step) const
{
    if (! accentOn || ! t.accentOn || t.accentAmount <= 0.0f || ! juce::isPositiveAndBelow (step, (int) t.accent.size()))
        return 1.0f;
    return 1.0f - t.accentAmount * (1.0f - t.accent[(size_t) step]);
}

void Kit::applyAccentShape (Track& t, int shape, int period)
{
    auto& accent = t.accent;
    t.accentShape = shape;
    t.accentPeriod = period;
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
juce::String Kit::builtInGrooveName (int type)
{
    static const char* names[] = { "Swing 16", "Swing 16 vintage", "Swing 8", "Swing 8 + 16", "Quintolet (5/4)",
                                   "Septolet (7/4)", u8"Pressé", "En retard", u8"Bégaiement", u8"Décalé",
                                   "Ivre", "Trop lent", "Trop rapide" };
    return juce::String::fromUTF8 (names[juce::jlimit (0, numBuiltInGrooves - 1, type)]);
}

juce::String Kit::grooveNameOf (int type) const
{
    if (type >= 100)
        return juce::isPositiveAndBelow (type - 100, (int) grooves.size()) ? grooves[(size_t) (type - 100)].name : builtInGrooveName (0);
    return builtInGrooveName (type);
}

int Kit::importGroove (const Groove& g)
{
    for (int i = 0; i < (int) grooves.size(); ++i)
        if (grooves[(size_t) i].name == g.name)
        {
            grooves[(size_t) i] = g;
            return 100 + i;
        }
    grooves.push_back (g);
    return 100 + (int) grooves.size() - 1;
}

Kit::Timing Kit::timingOf (const Track& t, juce::int64 step, double bpm) const
{
    Timing r;
    const auto a = (double) t.swing;
    const auto p = (int) (((step % 4) + 4) % 4);             // place dans le temps (0..3)
    const auto inBar = (int) (((step % 16) + 16) % 16);       // place dans la mesure (0..15)

    if (t.groove >= 100)
    {
        if (juce::isPositiveAndBelow (t.groove - 100, (int) grooves.size()))
        {
            const auto& g = grooves[(size_t) (t.groove - 100)];
            r.offset = a * (double) g.timing[(size_t) inBar];
            r.velocity = 1.0f - (float) a * (1.0f - g.velocity[(size_t) inBar]);
        }
    }
    else
    {
        static const double quint[4] = { 0.0, -0.2, 0.4, 0.2 };      // vers 5 notes par temps
        static const double sept[4]  = { 0.0, 0.143, 0.286, -0.143 }; // vers 7 notes par temps
        static const double eight[4] = { 0.0, 0.33, 0.67, 0.33 };
        static const double late[4]  = { 0.0, 0.15, 0.2, 0.25 };
        static const double offs[4]  = { 0.15, -0.1, 0.2, -0.05 };

        switch (t.groove)
        {
            case 1:  if (p % 2 == 1) { r.offset = a * 0.42; r.velocity = 1.0f - 0.25f * (float) a; } break;
            case 2:  r.offset = a * eight[p]; break;
            case 3:  r.offset = (p % 2 == 1 || p == 2) ? a * 0.35 : 0.0; break;
            case 4:  r.offset = a * quint[p]; break;
            case 5:  r.offset = a * sept[p]; break;
            case 6:  r.offset = p % 2 == 1 ? -a * 0.25 : (p == 0 ? 0.0 : -a * 0.05); break;
            case 7:  r.offset = a * late[p]; break;
            case 8:  if (p == 3) { r.offset = -a * 0.5; r.velocity = 1.0f - 0.3f * (float) a; } break;
            case 9:  r.offset = a * offs[(inBar / 4) % 4]; break;
            case 10: r.offset = a * (hash01 (step) - 0.5) * 0.6; r.velocity = 1.0f - 0.3f * (float) a * hash01 (step + 7919); break;
            case 11: r.offset = a * 0.4 * (double) inBar / 16.0; break;
            case 12: r.offset = -a * 0.4 * (double) inBar / 16.0; break;
            default: r.offset = p % 2 == 1 ? a * 0.5 : 0.0; break;     // Swing 16
        }
    }

    r.offset += (double) t.nudge * 0.025 * bpm / 15.0;     // 25 ms max ; une case = 15 / bpm secondes
    return r;
}

//==============================================================================
bool Groove::fromAgr (const juce::File& file, Groove& out)
{
    juce::MemoryBlock data;
    if (! file.loadFileAsData (data) || data.getSize() < 4)
        return false;

    juce::String text;
    const auto* bytes = static_cast<const juce::uint8*> (data.getData());
    if (bytes[0] == 0x1f && bytes[1] == 0x8b)
    {
        juce::MemoryInputStream raw (data, false);
        juce::GZIPDecompressorInputStream gz (&raw, false, juce::GZIPDecompressorInputStream::gzipFormat);
        text = gz.readEntireStreamAsString();
    }
    else
    {
        text = data.toString();
    }

    return fromAgrText (text, file.getFileNameWithoutExtension(), out);
}

bool Groove::fromAgrText (const juce::String& text, const juce::String& name, Groove& out)
{
    const auto xml = juce::parseXML (text);
    if (xml == nullptr)
        return false;

    // Les notes du clip du groove : <MidiNoteEvent Time=… Velocity=…> (Live 11+) ou <MidiNote …>.
    struct Note { double time; float vel; };
    std::vector<Note> notes;
    std::function<void (const juce::XmlElement&)> walk = [&] (const juce::XmlElement& e)
    {
        if ((e.hasTagName ("MidiNoteEvent") || e.hasTagName ("MidiNote")) && e.hasAttribute ("Time"))
            notes.push_back ({ e.getDoubleAttribute ("Time"), (float) e.getDoubleAttribute ("Velocity", 100.0) });
        for (auto* c : e.getChildIterator())
            walk (*c);
    };
    walk (*xml);

    if (notes.empty())
        return false;

    Groove g;
    g.name = name;
    float maxVel = 1.0f;
    for (auto& n : notes)
        maxVel = juce::jmax (maxVel, n.vel);

    // Pour chaque double-croche de la première mesure : la note la plus proche (à une demi-case près).
    for (int s = 0; s < 16; ++s)
    {
        const auto grid = s * 0.25;
        double best = 1.0e9;
        for (auto& n : notes)
        {
            const auto d = n.time - grid;
            if (std::abs (d) <= 0.125 && std::abs (d) < std::abs (best))
            {
                best = d;
                g.velocity[(size_t) s] = juce::jlimit (0.0f, 1.0f, n.vel / maxVel);
            }
        }
        g.timing[(size_t) s] = best < 1.0e8 ? (float) (best / 0.25) : 0.0f;
    }

    out = g;
    return true;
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
    root.setProperty ("accentOn", accentOn, nullptr);
    root.setProperty ("soloPattern", soloPattern, nullptr);
    root.setProperty ("chainStart", chainStart, nullptr);
    root.setProperty ("tuning", tuning, nullptr);

    juce::StringArray c;
    for (auto p : chain)
        c.add (juce::String (p));
    root.setProperty ("chain", c.joinIntoString (" "), nullptr);

    juce::ValueTree pats ("Patterns");
    for (auto& p : patterns)
    {
        juce::ValueTree pt ("Pattern");
        pt.setProperty ("length", p.length, nullptr);
        if (p.triplet)
            pt.setProperty ("triplet", true, nullptr);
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
        if (std::abs (t.detune) > 0.0f)    tr.setProperty ("detune", t.detune, nullptr);
        if (t.randomPan > 0.0f)            tr.setProperty ("randomPan", t.randomPan, nullptr);
        if (t.dna.isNotEmpty())            tr.setProperty ("dna", t.dna, nullptr);
        if (t.pitchEnv.isOn())
        {
            juce::ValueTree pe ("PitchEnv");
            pe.setProperty ("amount", t.pitchEnv.amount, nullptr);
            pe.setProperty ("attack", t.pitchEnv.attack, nullptr);
            pe.setProperty ("decay", t.pitchEnv.decay, nullptr);
            pe.setProperty ("sustain", t.pitchEnv.sustain, nullptr);
            pe.setProperty ("release", t.pitchEnv.release, nullptr);
            tr.appendChild (pe, nullptr);
        }
        tr.setProperty ("tone", t.tone, nullptr);
        tr.setProperty ("filter", t.filter, nullptr);
        tr.setProperty ("filterType", t.filterType, nullptr);
        tr.setProperty ("drive", t.drive, nullptr);
        tr.setProperty ("resonance", t.resonance, nullptr);
        tr.setProperty ("keepLow", t.keepLow, nullptr);
        tr.setProperty ("voices", t.voices, nullptr);
        tr.setProperty ("accent", floatsToString (t.accent), nullptr);
        tr.setProperty ("accentAmount", t.accentAmount, nullptr);
        tr.setProperty ("accentOn", t.accentOn, nullptr);
        tr.setProperty ("accentShape", t.accentShape, nullptr);
        tr.setProperty ("accentPeriod", t.accentPeriod, nullptr);
        tr.setProperty ("velSens", t.velSens, nullptr);
        tr.setProperty ("reverse", t.reverse, nullptr);
        tr.setProperty ("choke", t.choke, nullptr);
        tr.setProperty ("send1", t.send1, nullptr);
        tr.setProperty ("send2", t.send2, nullptr);
        tr.setProperty ("swing", t.swing, nullptr);
        tr.setProperty ("nudge", t.nudge, nullptr);
        tr.setProperty ("note", t.note, nullptr);
        tr.setProperty ("output", t.output, nullptr);
        tr.setProperty ("groove", t.groove, nullptr);
        tr.setProperty ("grooveName", t.grooveName, nullptr);

        for (auto& l : t.layers)
        {
            juce::ValueTree ly ("Layer");
            ly.setProperty ("sample", l.sample, nullptr);
            ly.setProperty ("category", l.category, nullptr);
            ly.setProperty ("level", l.level, nullptr);
            ly.setProperty ("pan", l.pan, nullptr);
            ly.setProperty ("pitch", l.pitch, nullptr);
            ly.setProperty ("start", l.start, nullptr);
            ly.setProperty ("mute", l.mute, nullptr);
            tr.appendChild (ly, nullptr);
        }

        if (! t.edit.isDefault() || t.edit.snap)
        {
            juce::ValueTree ed ("Edit");
            ed.setProperty ("start", t.edit.start, nullptr);
            ed.setProperty ("end", t.edit.end, nullptr);
            ed.setProperty ("loop", t.edit.loop, nullptr);
            ed.setProperty ("loopStart", t.edit.loopStart, nullptr);
            ed.setProperty ("loopEnd", t.edit.loopEnd, nullptr);
            ed.setProperty ("fadeIn", t.edit.fadeIn, nullptr);
            ed.setProperty ("fadeOut", t.edit.fadeOut, nullptr);
            ed.setProperty ("snap", t.edit.snap, nullptr);
            ed.setProperty ("stereo", t.edit.stereo, nullptr);
            ed.setProperty ("invert", t.edit.invert, nullptr);
            ed.setProperty ("gain", t.edit.gain, nullptr);
            tr.appendChild (ed, nullptr);
        }

        for (size_t k = 0; k < t.steps.size(); ++k)
        {
            juce::ValueTree st ("Steps");
            st.setProperty ("v", floatsToString (t.steps[k]), nullptr);
            if (k < t.rolls.size())
                if (const auto r = bytesToString (t.rolls[k], 1); r.isNotEmpty())
                    st.setProperty ("roll", r, nullptr);
            if (k < t.tunes.size())
                if (const auto r = bytesToString (t.tunes[k], 0); r.isNotEmpty())
                    st.setProperty ("tune", r, nullptr);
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

    juce::ValueTree grs ("Grooves");
    for (auto& g : grooves)
    {
        juce::ValueTree gr ("Groove");
        gr.setProperty ("name", g.name, nullptr);
        juce::StringArray tm, vl;
        for (int i = 0; i < 16; ++i) { tm.add (juce::String (g.timing[(size_t) i], 3)); vl.add (juce::String (g.velocity[(size_t) i], 3)); }
        gr.setProperty ("timing", tm.joinIntoString (" "), nullptr);
        gr.setProperty ("velocity", vl.joinIntoString (" "), nullptr);
        grs.appendChild (gr, nullptr);
    }
    root.appendChild (grs, nullptr);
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
    // Avant la 3.2.1, une seule courbe d'accentuation pour tout le kit : chaque piste en reçoit une copie.
    const auto oldAccent = stringToFloats (root.getProperty ("accent").toString(), 1.0f);
    const auto oldAmount = juce::jlimit (0.0f, 1.0f, (float) root.getProperty ("accentAmount", 0.0f));
    k.accentOn = (bool) root.getProperty ("accentOn", true);
    k.soloPattern = (bool) root.getProperty ("soloPattern", false);
    k.tuning = juce::jlimit (400.0f, 480.0f, (float) root.getProperty ("tuning", 440.0f));

    for (auto gr : root.getChildWithName ("Grooves"))
    {
        Groove g;
        g.name = gr.getProperty ("name").toString();
        const auto tm = juce::StringArray::fromTokens (gr.getProperty ("timing").toString(), " ", "");
        const auto vl = juce::StringArray::fromTokens (gr.getProperty ("velocity").toString(), " ", "");
        for (int i = 0; i < 16; ++i)
        {
            g.timing[(size_t) i] = juce::jlimit (-1.0f, 1.0f, tm[i].getFloatValue());
            g.velocity[(size_t) i] = i < vl.size() ? juce::jlimit (0.0f, 1.0f, vl[i].getFloatValue()) : 1.0f;
        }
        k.grooves.push_back (g);
    }

    for (auto p : root.getChildWithName ("Patterns"))
    {
        Pattern pt;
        pt.length = juce::jlimit (1, maxSteps, (int) p.getProperty ("length", 16));
        pt.triplet = (bool) p.getProperty ("triplet", false);
        k.patterns.push_back (pt);
    }
    if (k.patterns.empty())
        k.patterns.push_back ({});

    for (auto& c : juce::StringArray::fromTokens (root.getProperty ("chain").toString(), " ", ""))
        if (c.isNotEmpty() && juce::isPositiveAndBelow (c.getIntValue(), (int) k.patterns.size()))
            k.chain.push_back (c.getIntValue());

    k.editPattern = juce::jlimit (0, (int) k.patterns.size() - 1, (int) root.getProperty ("editPattern", 0));
    k.chainStart = juce::jlimit (0, juce::jmax (0, (int) k.chain.size() - 1), (int) root.getProperty ("chainStart", 0));

    for (auto tr : root.getChildWithName ("Tracks"))
    {
        if ((int) k.tracks.size() >= maxTracks)
            break;

        Track t;
        t.id = (int) tr.getProperty ("id", k.nextId);
        k.nextId = juce::jmax (k.nextId, t.id + 1);
        t.name = tr.getProperty ("name").toString();
        t.sample = tr.getProperty ("sample").toString();
        t.category = juce::jlimit (0, Track::maxCategory, (int) tr.getProperty ("category", 11));
        t.mute = (bool) tr.getProperty ("mute", false);
        t.solo = (bool) tr.getProperty ("solo", false);
        t.level = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("level", t.level));
        t.pan = juce::jlimit (-1.0f, 1.0f, (float) tr.getProperty ("pan", 0.0f));
        t.attack = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("attack", 0.0f));
        t.decay = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("decay", 1.0f));
        t.curve = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("curve", 0.5f));
        t.pitch = juce::jlimit (-24.0f, 24.0f, (float) tr.getProperty ("pitch", 0.0f));
        t.detune = juce::jlimit (-50.0f, 50.0f, (float) tr.getProperty ("detune", 0.0f));
        t.randomPan = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("randomPan", 0.0f));
        t.dna = tr.getProperty ("dna").toString();
        if (auto pe = tr.getChildWithName ("PitchEnv"); pe.isValid())
        {
            t.pitchEnv.amount = juce::jlimit (-48.0f, 48.0f, (float) pe.getProperty ("amount", 0.0f));
            t.pitchEnv.attack = juce::jlimit (0.0f, 2000.0f, (float) pe.getProperty ("attack", 0.0f));
            t.pitchEnv.decay = juce::jlimit (1.0f, 5000.0f, (float) pe.getProperty ("decay", 120.0f));
            t.pitchEnv.sustain = juce::jlimit (0.0f, 1.0f, (float) pe.getProperty ("sustain", 0.0f));
            t.pitchEnv.release = juce::jlimit (1.0f, 5000.0f, (float) pe.getProperty ("release", 50.0f));
        }
        t.tone = juce::jlimit (-1.0f, 1.0f, (float) tr.getProperty ("tone", 0.0f));
        t.filter = juce::jlimit (-1.0f, 1.0f, (float) tr.getProperty ("filter", 0.0f));
        t.filterType = juce::jlimit (0, numFilterTypes - 1, (int) tr.getProperty ("filterType", 0));
        t.drive = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("drive", 0.0f));
        t.resonance = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("resonance", 0.2f));
        t.keepLow = (bool) tr.getProperty ("keepLow", true);
        t.voices = juce::jlimit (1, 8, (int) tr.getProperty ("voices", 1));
        if (tr.hasProperty ("accent"))
        {
            t.accent = stringToFloats (tr.getProperty ("accent").toString(), 1.0f);
            t.accentAmount = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("accentAmount", 0.0f));
        }
        else
        {
            t.accent = oldAccent;
            t.accentAmount = oldAmount;
        }
        t.accentOn = (bool) tr.getProperty ("accentOn", true);
        t.accentShape = juce::jlimit (-1, 4, (int) tr.getProperty ("accentShape", -1));
        t.accentPeriod = juce::jlimit (2, 8, (int) tr.getProperty ("accentPeriod", 4));
        t.velSens = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("velSens", 0.5f));
        t.reverse = (bool) tr.getProperty ("reverse", false);
        t.choke = juce::jlimit (0, 4, (int) tr.getProperty ("choke", 0));
        t.send1 = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("send1", 0.0f));
        t.send2 = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("send2", 0.0f));
        t.swing = juce::jlimit (0.0f, 1.0f, (float) tr.getProperty ("swing", 0.0f));
        t.nudge = juce::jlimit (-1.0f, 1.0f, (float) tr.getProperty ("nudge", 0.0f));
        t.note = juce::jlimit (0, 127, (int) tr.getProperty ("note", 36));
        t.output = juce::jlimit (0, numOutputs, (int) tr.getProperty ("output", 0));
        t.grooveName = tr.getProperty ("grooveName").toString();
        t.groove = (int) tr.getProperty ("groove", 0);
        if (t.groove >= 100)
        {
            t.groove = 0;
            for (int g = 0; g < (int) k.grooves.size(); ++g)
                if (k.grooves[(size_t) g].name == t.grooveName)
                    t.groove = 100 + g;
        }
        else
        {
            t.groove = juce::jlimit (0, numBuiltInGrooves - 1, t.groove);
        }

        if (auto ed = tr.getChildWithName ("Edit"); ed.isValid())
        {
            auto& e = t.edit;
            e.start = juce::jlimit (0.0f, 1.0f, (float) ed.getProperty ("start", 0.0f));
            e.end = juce::jlimit (e.start, 1.0f, (float) ed.getProperty ("end", 1.0f));
            e.loop = (bool) ed.getProperty ("loop", false);
            e.loopStart = juce::jlimit (0.0f, 1.0f, (float) ed.getProperty ("loopStart", 0.5f));
            e.loopEnd = juce::jlimit (e.loopStart, 1.0f, (float) ed.getProperty ("loopEnd", 1.0f));
            e.fadeIn = juce::jlimit (0.0f, 2000.0f, (float) ed.getProperty ("fadeIn", 0.0f));
            e.fadeOut = juce::jlimit (0.0f, 2000.0f, (float) ed.getProperty ("fadeOut", 0.0f));
            e.snap = (bool) ed.getProperty ("snap", false);
            e.stereo = juce::jlimit (0, 2, (int) ed.getProperty ("stereo", 0));
            e.invert = (bool) ed.getProperty ("invert", false);
            e.gain = juce::jlimit (-24.0f, 12.0f, (float) ed.getProperty ("gain", 0.0f));
        }

        for (auto ly : tr)
            if (ly.hasType ("Layer") && (int) t.layers.size() < Track::maxLayers)
            {
                Track::Layer l;
                l.sample = ly.getProperty ("sample").toString();
                l.category = juce::jlimit (0, Track::maxCategory, (int) ly.getProperty ("category", 11));
                l.level = juce::jlimit (0.0f, 1.0f, (float) ly.getProperty ("level", l.level));
                l.pan = juce::jlimit (-1.0f, 1.0f, (float) ly.getProperty ("pan", 0.0f));
                l.pitch = juce::jlimit (-24.0f, 24.0f, (float) ly.getProperty ("pitch", 0.0f));
                l.start = juce::jlimit (0.0f, 0.9f, (float) ly.getProperty ("start", 0.0f));
                l.mute = (bool) ly.getProperty ("mute", false);
                t.layers.push_back (l);
            }

        for (auto st : tr)
            if (st.hasType ("Steps"))
            {
                t.steps.push_back (stringToFloats (st.getProperty ("v").toString(), 0.0f));
                t.rolls.push_back (stringToBytes (st.getProperty ("roll").toString(), 1, 1, 4));
                t.tunes.push_back (stringToBytes (st.getProperty ("tune").toString(), 0, -24, 24));
            }

        t.fitPatterns (k.patterns.size());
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
    // 960 tics MIDI par noire : un tic du kit (1/12 de temps) = 80 tics MIDI.
    constexpr double midiPerTick = 960.0 / ticksPerBeat;
    juce::MidiMessageSequence seq;

    // L'export reprend toujours l'ordre de lecture complet (ou le pattern affiché s'il est vide).
    auto full = *this;
    full.soloPattern = false;
    full.chainStart = 0;
    const auto total = full.totalTicks();
    for (juce::int64 tick = 0; tick < total; )
    {
        const auto pos = full.locateTick (tick);
        const auto stepTicks = (double) pos.stepTicks;
        const auto triplet = pos.stepTicks != 3;
        for (int i = 0; i < (int) tracks.size(); ++i)
        {
            if (track >= 0 && i != track)
                continue;

            const auto& t = tracks[(size_t) i];
            const auto v = t.stepAt (pos.pattern, pos.step);
            if (v <= 0.0f)
                continue;

            // Groove : sur les doubles-croches seulement ; en ternaire, seul le décalage fin compte.
            auto timing = triplet ? Timing {} : timingOf (t, tick / 3, tempo);
            if (triplet)
                timing.offset = (double) t.nudge * 0.025 * tempo / 60.0 * ticksPerBeat / stepTicks;
            const auto vel = juce::jlimit (1, 127, juce::roundToInt (127.0f * v * accentAt (t, pos.step) * timing.velocity));
            const auto start = juce::jmax (0.0, ((double) tick + timing.offset * stepTicks) * midiPerTick);
            const auto rolls = t.rollAt (pos.pattern, pos.step);
            // Clip d'une seule piste : joué par un Simpler, dont la note de base est Do 3 (60) ;
            // la hauteur du pas devient la note. Kit entier : la note de chaque piste (Drum Rack).
            const auto note = track >= 0 ? juce::jlimit (0, 127, 60 + t.tuneAt (pos.pattern, pos.step)) : t.note;
            const auto len = stepTicks * midiPerTick / rolls;
            for (int r = 0; r < rolls; ++r)
            {
                seq.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel), start + r * len);
                seq.addEvent (juce::MidiMessage::noteOff (1, note), start + r * len + len * 0.5);
            }
        }
        tick += pos.stepTicks - pos.tickInStep;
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
    auto full = *this;
    full.soloPattern = false;
    full.chainStart = 0;
    meta.addEvent (juce::MidiMessage::endOfTrack(), (double) full.totalTicks() * (960.0 / ticksPerBeat));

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
